/*******************************************************************************************************
 DkMobileErase.cpp

 nomacs is a fast and small image viewer with the capability of synchronizing multiple instances

 Touch UI for phones, see DkMobile.h

 This file is part of nomacs.

 nomacs is free software: you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation, either version 3 of the License, or
 (at your option) any later version.

 nomacs is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with this program.  If not, see <http://www.gnu.org/licenses/>.

 *******************************************************************************************************/

#include "DkMobileErase.h"

#include <QDir>
#include <QFileInfo>
#include <QMutex>
#include <QMutexLocker>
#include <QRandomGenerator>
#include <QStandardPaths>
#include <QThread>
#include <QtMath>

#include <algorithm>
#include <atomic>
#include <limits>
#include <memory>
#include <vector>

#ifdef WITH_ONNXRUNTIME
#include <onnxruntime_cxx_api.h>
#endif

namespace nmc
{
namespace
{
const int modelSize = 512; // input and output of the model, pixels
const double contextFactor = 2.6; // crop side / longer side of the painted area
const char *modelFile = "lama_fp32.onnx";

#ifdef WITH_ONNXRUNTIME
struct Lama {
    Ort::Env env{ORT_LOGGING_LEVEL_WARNING, "nomacs"};
    std::unique_ptr<Ort::Session> session;
    QString sessionPath;
    QMutex mutex; // one run at a time, guards session
    QMutex runMutex; // guards running
    Ort::RunOptions *running = nullptr;
    std::atomic<bool> cancelled{false};
    std::atomic<bool> loaded{false};
};

Lama &lama()
{
    static Lama l;
    return l;
}

// loads the model if it is not loaded yet, throws like ONNX Runtime does. Call with l.mutex locked
void ensureSession(Lama &l, const QString &path)
{
    if (l.session && l.sessionPath == path)
        return;

    // this takes 20 s and more on a phone, whatever the optimization level: see preload()
    Ort::SessionOptions options;
    options.SetIntraOpNumThreads(qBound(1, QThread::idealThreadCount(), 4)); // more is not faster on phones
    options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
    l.loaded = false;
    l.session.reset();
    l.sessionPath.clear();
    l.session = std::make_unique<Ort::Session>(l.env, path.toLocal8Bit().constData(), options);
    l.sessionPath = path;
    l.loaded = true;
}
#endif

// crop around the painted area: square where the image allows it
QRect contextRect(const QSize &img, const QRect &bounds)
{
    const int side = qMax(modelSize, qRound(contextFactor * qMax(bounds.width(), bounds.height())));
    const int w = qMin(side, img.width());
    const int h = qMin(side, img.height());
    const int x = qBound(0, bounds.center().x() - w / 2, img.width() - w);
    const int y = qBound(0, bounds.center().y() - h / 2, img.height() - h);
    return QRect(x, y, w, h);
}

// The fill comes out of the model with 512 pixels and is stretched over the crop: it lacks the fine
// texture (grain, fabric, wood) of the photo around it. That texture is what the photo loses when it is
// scaled down to the size of the model and up again, so outside of the hole it is known. For every small
// block of the hole we look for a place outside of it that looks alike at the size of the model, and add
// the fine texture of that place to the fill.
//   fill:    the stretched output of the model, size of the crop, changed in place
//   photo:   the crop of the photo
//   coarse:  the photo scaled to the size of the model and back, size of the crop
//   small:   the photo at the size of the model
//   filled:  the output of the model
//   hole:    0 / 255 at the size of the model
void addDetail(QImage &fill, const QImage &photo, const QImage &coarse, const QImage &small, const QImage &filled, const QImage &hole)
{
    const int n = small.width();
    const int cw = fill.width(), ch = fill.height();
    const double fx = static_cast<double>(cw) / n, fy = static_cast<double>(ch) / n;
    if (qMax(fx, fy) < 1.25)
        return; // nothing was lost

    const int block = 8, stride = 6; // pixels of the model
    const int localTries = 160, globalTries = 90, localRange = 96;

    // places whose block does not touch the hole
    std::vector<uchar> valid(n * n, 0);
    std::vector<int> places;
    QRect holeBox;
    for (int y = 0; y < n; y++) {
        const uchar *h = hole.constScanLine(y);
        for (int x = 0; x < n; x++) {
            if (h[x])
                holeBox |= QRect(x, y, 1, 1);
        }
    }
    if (holeBox.isEmpty())
        return;

    for (int y = 0; y + block <= n; y++) {
        for (int x = 0; x + block <= n; x++) {
            bool ok = true;
            for (int dy = 0; dy < block && ok; dy++) {
                const uchar *h = hole.constScanLine(y + dy) + x;
                for (int dx = 0; dx < block; dx++) {
                    if (h[dx]) {
                        ok = false;
                        break;
                    }
                }
            }
            if (ok) {
                valid[y * n + x] = 1;
                places.push_back(y * n + x);
            }
        }
    }
    if (places.empty())
        return;

    // the texture is summed up over the area of the hole (crop pixels), blocks overlap with soft borders
    const QRect area = QRect(qFloor(holeBox.left() * fx),
                             qFloor(holeBox.top() * fy),
                             qCeil((holeBox.width() + block) * fx) + 1,
                             qCeil((holeBox.height() + block) * fy) + 1)
                           .intersected(QRect(0, 0, cw, ch));
    const int aw = area.width(), ah = area.height();
    std::vector<float> sum(static_cast<size_t>(aw) * ah * 3, 0.0f), weight(static_cast<size_t>(aw) * ah, 0.0f);

    QRandomGenerator rng(20261214); // the same result every time

    auto cost = [&](int bx, int by, int sx, int sy, long best) {
        long c = 0;
        for (int dy = 0; dy < block; dy++) {
            const uchar *a = filled.constScanLine(by + dy) + 3 * bx;
            const uchar *b = small.constScanLine(sy + dy) + 3 * sx;
            for (int i = 0; i < 3 * block; i++) {
                const int d = a[i] - b[i];
                c += d * d;
            }
            if (c >= best)
                break;
        }
        return c;
    };

    for (int by = qMax(0, holeBox.top() - stride); by <= qMin(n - block, holeBox.bottom()); by += stride) {
        for (int bx = qMax(0, holeBox.left() - stride); bx <= qMin(n - block, holeBox.right()); bx += stride) {
            // only blocks with a part of the hole
            bool inHole = false;
            for (int dy = 0; dy < block && !inHole; dy++) {
                const uchar *h = hole.constScanLine(by + dy) + bx;
                for (int dx = 0; dx < block; dx++) {
                    if (h[dx]) {
                        inHole = true;
                        break;
                    }
                }
            }
            if (!inHole)
                continue;

            // near places first: the texture changes with the distance to the camera
            long best = std::numeric_limits<long>::max();
            int bsx = -1, bsy = -1;
            for (int t = 0; t < localTries + globalTries; t++) {
                int sx, sy;
                if (t < localTries) {
                    sx = bx + rng.bounded(-localRange, localRange + 1);
                    sy = by + rng.bounded(-localRange, localRange + 1);
                    if (sx < 0 || sy < 0 || sx + block > n || sy + block > n || !valid[sy * n + sx])
                        continue;
                } else {
                    const int pl = places[rng.bounded(static_cast<quint32>(places.size()))];
                    sx = pl % n;
                    sy = pl / n;
                }
                const long far = 3L * (qAbs(sx - bx) + qAbs(sy - by));
                if (far >= best)
                    continue;
                const long c = cost(bx, by, sx, sy, best - far) + far;
                if (c < best) {
                    best = c;
                    bsx = sx;
                    bsy = sy;
                }
            }
            if (bsx < 0)
                continue;

            // copy the fine texture of the place found, crop pixels
            const int x0 = qRound(bx * fx), x1 = qMin(cw, qRound((bx + block) * fx));
            const int y0 = qRound(by * fy), y1 = qMin(ch, qRound((by + block) * fy));
            const int ox = qRound((bsx - bx) * fx), oy = qRound((bsy - by) * fy);
            const double rampX = qMax(1.0, (block - stride) * fx), rampY = qMax(1.0, (block - stride) * fy);

            for (int y = y0; y < y1; y++) {
                const int sy = qBound(0, y + oy, ch - 1);
                const uchar *p = photo.constScanLine(sy);
                const uchar *c = coarse.constScanLine(sy);
                const float wy = static_cast<float>(qMin(1.0, qMin((y - y0 + 1) / rampY, (y1 - y) / rampY)));
                if (y < area.top() || y > area.bottom())
                    continue;
                for (int x = x0; x < x1; x++) {
                    if (x < area.left() || x > area.right())
                        continue;
                    const int sx = qBound(0, x + ox, cw - 1);
                    const float w = wy * static_cast<float>(qMin(1.0, qMin((x - x0 + 1) / rampX, (x1 - x) / rampX)));
                    const size_t i = static_cast<size_t>(y - area.top()) * aw + (x - area.left());
                    for (int k = 0; k < 3; k++)
                        sum[3 * i + k] += w * (p[3 * sx + k] - c[3 * sx + k]);
                    weight[i] += w;
                }
            }
        }
    }

    for (int y = 0; y < ah; y++) {
        uchar *d = fill.scanLine(area.top() + y) + 3 * area.left();
        for (int x = 0; x < aw; x++) {
            const size_t i = static_cast<size_t>(y) * aw + x;
            if (weight[i] <= 0.0f)
                continue;
            for (int k = 0; k < 3; k++)
                d[3 * x + k] = static_cast<uchar>(qBound(0, qRound(d[3 * x + k] + sum[3 * i + k] / weight[i]), 255));
        }
    }
}

// 3x3 box filter, softens the border between the fill and the photo
void blurAlpha(QImage &a)
{
    const QImage src = a.copy();
    const int w = a.width(), h = a.height();

    for (int y = 0; y < h; y++) {
        uchar *d = a.scanLine(y);
        for (int x = 0; x < w; x++) {
            int sum = 0;
            for (int dy = -1; dy <= 1; dy++) {
                const uchar *s = src.constScanLine(qBound(0, y + dy, h - 1));
                for (int dx = -1; dx <= 1; dx++)
                    sum += s[qBound(0, x + dx, w - 1)];
            }
            d[x] = static_cast<uchar>(sum / 9);
        }
    }
}
}

bool DkMobileEraser::isAvailable()
{
#ifdef WITH_ONNXRUNTIME
    return true;
#else
    return false;
#endif
}

QStringList DkMobileEraser::modelSearchPaths()
{
    QStringList paths;

    const QString env = qEnvironmentVariable("NOMACS_ERASE_MODEL");
    if (!env.isEmpty())
        paths << env;

    // ~/.local/share/nomacs/models, /usr/share/nomacs/models, ...
    for (const QString &dir : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation))
        paths << QDir(dir).filePath(QStringLiteral("nomacs/models/") + modelFile);

    return paths;
}

QString DkMobileEraser::modelPath()
{
    const QStringList paths = modelSearchPaths();
    for (const QString &p : paths) {
        if (QFileInfo(p).isFile())
            return p;
    }

    return QString();
}

void DkMobileEraser::cancel()
{
#ifdef WITH_ONNXRUNTIME
    Lama &l = lama();
    l.cancelled = true;

    QMutexLocker lock(&l.runMutex);
    if (l.running)
        l.running->SetTerminate();
#endif
}

bool DkMobileEraser::isLoaded()
{
#ifdef WITH_ONNXRUNTIME
    return lama().loaded;
#else
    return false;
#endif
}

void DkMobileEraser::preload()
{
#ifdef WITH_ONNXRUNTIME
    const QString path = modelPath();
    if (path.isEmpty())
        return;

    Lama &l = lama();
    QMutexLocker lock(&l.mutex);
    try {
        ensureSession(l, path);
    } catch (const std::exception &) {
        // erase() reports it
    }
#endif
}

void DkMobileEraser::releaseModel()
{
#ifdef WITH_ONNXRUNTIME
    Lama &l = lama();
    if (!l.mutex.tryLock())
        return; // in use

    l.loaded = false;
    l.session.reset();
    l.sessionPath.clear();
    l.mutex.unlock();
#endif
}

QImage DkMobileEraser::erase(const QImage &img, const QImage &mask, const QRect &bounds, QString *error)
{
    auto fail = [error](const QString &msg) {
        if (error)
            *error = msg;
        return QImage();
    };

#ifndef WITH_ONNXRUNTIME
    Q_UNUSED(img)
    Q_UNUSED(mask)
    Q_UNUSED(bounds)
    return fail(QStringLiteral("nomacs was built without ONNX Runtime"));
#else
    const QRect area = bounds.intersected(img.rect());
    if (img.isNull() || mask.size() != img.size() || mask.format() != QImage::Format_Grayscale8 || area.isEmpty())
        return fail(QStringLiteral("nothing to erase"));

    const QString path = modelPath();
    if (path.isEmpty())
        return fail(QStringLiteral("model not found"));

    Lama &l = lama();
    QMutexLocker lock(&l.mutex);
    l.cancelled = false;

    const QRect crop = contextRect(img.size(), area);
    const int n = modelSize;

    const QImage small = img.copy(crop)
                             .convertToFormat(QImage::Format_RGB888)
                             .scaled(n, n, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                             .convertToFormat(QImage::Format_RGB888);
    QImage hole = mask.copy(crop)
                      .scaled(n, n, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                      .convertToFormat(QImage::Format_Grayscale8);

    // every touched pixel is a hole: soft borders would leave a ghost of the object
    std::vector<float> imageData(3 * n * n), maskData(n * n);
    for (int y = 0; y < n; y++) {
        const uchar *s = small.constScanLine(y);
        uchar *m = hole.scanLine(y);
        for (int x = 0; x < n; x++) {
            for (int c = 0; c < 3; c++)
                imageData[c * n * n + y * n + x] = s[3 * x + c] / 255.0f;
            m[x] = m[x] ? 255 : 0;
            maskData[y * n + x] = m[x] ? 1.0f : 0.0f;
        }
    }

    QImage filled(n, n, QImage::Format_RGB888);

    try {
        ensureSession(l, path);

        if (l.cancelled)
            return QImage();

        Ort::Session &session = *l.session;
        Ort::AllocatorWithDefaultOptions allocator;

        if (session.GetInputCount() != 2 || session.GetOutputCount() < 1)
            return fail(QStringLiteral("unexpected model"));

        // the mask is the input with "mask" in its name, else the second one
        std::vector<Ort::AllocatedStringPtr> names;
        names.push_back(session.GetInputNameAllocated(0, allocator));
        names.push_back(session.GetInputNameAllocated(1, allocator));
        names.push_back(session.GetOutputNameAllocated(0, allocator));
        const bool maskFirst = QByteArray(names[0].get()).toLower().contains("mask");

        const int64_t imageShape[] = {1, 3, n, n};
        const int64_t maskShape[] = {1, 1, n, n};
        const Ort::MemoryInfo mem = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);

        std::vector<Ort::Value> inputs;
        Ort::Value imageTensor = Ort::Value::CreateTensor<float>(mem, imageData.data(), imageData.size(), imageShape, 4);
        Ort::Value maskTensor = Ort::Value::CreateTensor<float>(mem, maskData.data(), maskData.size(), maskShape, 4);
        if (maskFirst) {
            inputs.push_back(std::move(maskTensor));
            inputs.push_back(std::move(imageTensor));
        } else {
            inputs.push_back(std::move(imageTensor));
            inputs.push_back(std::move(maskTensor));
        }

        const char *inputNames[] = {names[0].get(), names[1].get()};
        const char *outputNames[] = {names[2].get()};

        Ort::RunOptions run;
        {
            QMutexLocker runLock(&l.runMutex);
            l.running = &run;
        }
        if (l.cancelled)
            run.SetTerminate();

        std::vector<Ort::Value> outputs;
        try {
            outputs = session.Run(run, inputNames, inputs.data(), 2, outputNames, 1);
        } catch (...) {
            QMutexLocker runLock(&l.runMutex);
            l.running = nullptr;
            throw;
        }
        {
            QMutexLocker runLock(&l.runMutex);
            l.running = nullptr;
        }

        if (l.cancelled)
            return QImage();

        const std::vector<int64_t> shape = outputs[0].GetTensorTypeAndShapeInfo().GetShape();
        if (shape != std::vector<int64_t>{1, 3, n, n})
            return fail(QStringLiteral("unexpected model output"));

        // the exports differ: 0-255 or 0-1
        const float *out = outputs[0].GetTensorData<float>();
        const float peak = *std::max_element(out, out + 3 * n * n);
        const float gain = peak <= 1.5f ? 255.0f : 1.0f;

        for (int y = 0; y < n; y++) {
            uchar *d = filled.scanLine(y);
            for (int x = 0; x < n; x++) {
                for (int c = 0; c < 3; c++)
                    d[3 * x + c] = static_cast<uchar>(qBound(0.0f, out[c * n * n + y * n + x] * gain + 0.5f, 255.0f));
            }
        }
    } catch (const Ort::Exception &e) {
        if (l.cancelled)
            return QImage();
        return fail(QString::fromUtf8(e.what()));
    } catch (const std::exception &e) {
        return fail(QString::fromUtf8(e.what()));
    }

    // back to the size of the crop, with the fine texture of the photo
    QImage fill = filled.scaled(crop.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                      .convertToFormat(QImage::Format_RGB888);
    {
        const QImage photo = img.copy(crop).convertToFormat(QImage::Format_RGB888);
        const QImage coarse = small.scaled(crop.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                                  .convertToFormat(QImage::Format_RGB888);
        addDetail(fill, photo, coarse, small, filled, hole);
    }

    // blended into the photo with a soft border
    blurAlpha(hole);
    const QImage alpha = hole.scaled(crop.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                             .convertToFormat(QImage::Format_Grayscale8);

    QImage result = img;
    if (result.format() != QImage::Format_RGB32 && result.format() != QImage::Format_ARGB32)
        result = result.convertToFormat(result.hasAlphaChannel() ? QImage::Format_ARGB32 : QImage::Format_RGB32);

    for (int y = 0; y < crop.height(); y++) {
        QRgb *d = reinterpret_cast<QRgb *>(result.scanLine(crop.y() + y)) + crop.x();
        const uchar *f = fill.constScanLine(y);
        const uchar *a = alpha.constScanLine(y);
        for (int x = 0; x < crop.width(); x++) {
            const int k = a[x];
            if (!k)
                continue;
            const QRgb o = d[x];
            d[x] = qRgba((f[3 * x] * k + qRed(o) * (255 - k)) / 255,
                         (f[3 * x + 1] * k + qGreen(o) * (255 - k)) / 255,
                         (f[3 * x + 2] * k + qBlue(o) * (255 - k)) / 255,
                         qAlpha(o));
        }
    }

    return result;
#endif
}

}
