/*******************************************************************************************************
 DkMobile.cpp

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

#include "DkMobile.h"
#include "DkMobileErase.h"

#include "DkActionManager.h"
#include "DkBasicLoader.h"
#include "DkCentralWidget.h"
#include "DkControlWidget.h"
#include "DkImageContainer.h"
#include "DkImageStorage.h"
#include "DkManipulatorsIpl.h"
#include "DkMath.h"
#include "DkNoMacs.h"
#include "DkSettings.h"
#include "DkViewPort.h"
#include "DkWidgets.h"

#include <QApplication>
#include <QBoxLayout>
#include <QDialog>
#include <QEvent>
#include <QFutureWatcher>
#include <QGuiApplication>
#include <QGestureEvent>
#include <QInputMethod>
#include <QLabel>
#include <QLineEdit>
#include <QTouchEvent>
#include <QWheelEvent>
#include <QtMath>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QProgressBar>
#include <QScreen>
#include <QSignalBlocker>
#include <QSlider>
#include <QTimer>
#include <QtConcurrentRun>
#include <QToolButton>

#include <cmath>

namespace nmc
{
namespace
{
// logical pixels
const int barHeight = 56;
const int barBottomGap = 28;
const int iconSize = 28;
const int cornerButton = 52;

// one light grey for all icons of the bars
const QColor iconColor(200, 200, 200);
const QColor iconColorGroup(200, 200, 200);

// crop ratios offered by the ratio button, 0:0 is free
struct CropRatio {
    const char *name;
    float w;
    float h;
};
const CropRatio cropRatios[] = {
    {QT_TRANSLATE_NOOP("nmc::DkMobileUi", "Free"), 0, 0},
    {"1:1", 1, 1},
    {"4:3", 4, 3},
    {"3:4", 3, 4},
    {"16:9", 16, 9},
    {"9:16", 9, 16},
};
const int numCropRatios = sizeof(cropRatios) / sizeof(cropRatios[0]);

// our own look, independent of the nomacs theme: dark, flat, big touch targets
const char *mobileStyleSheet = R"(
#DkMobileBar, #DkMobileCropBar {
    background-color: rgba(40, 40, 40, 209);
    border: none;
}
#DkMobileBarGroup {
    background: transparent;
    border: none;
}
#DkMobileBar QToolButton, #DkMobileCropBar QToolButton, #DkMobileEditPanel QToolButton {
    background: transparent;
    border: none;
    border-radius: 6px;
    margin: 0px;
    padding: 0px;
    color: #f0f0f0;
    font-size: 16px;
}
#DkMobileBar QToolButton:pressed, #DkMobileCropBar QToolButton:pressed, #DkMobileEditPanel QToolButton:pressed {
    background-color: rgba(255, 255, 255, 45);
}
#DkMobileBar QToolButton:checked {
    background-color: rgba(0, 204, 255, 110);
}
#DkMobileBar QToolButton:disabled {
    background: transparent;
}
#DkMobileEditPanel {
    background-color: rgba(30, 30, 30, 150);
    border: none;
}
#DkMobileEditPanel QLabel {
    background: transparent;
    color: #f0f0f0;
    font-size: 15px;
}
#DkMobileEditPanel QLabel#DkMobilePanelTitle {
    font-size: 17px;
    font-weight: bold;
}
#DkMobileEditPanel QLabel#DkMobileSliderValue {
    color: #00ccff;
}
#DkMobileEditPanel QSlider, #DkMobileCropBar QSlider {
    background: transparent;
    min-height: 40px;
}
#DkMobileEditPanel QSlider::groove:horizontal, #DkMobileCropBar QSlider::groove:horizontal {
    height: 4px;
    background: #6e6e6e;
    border-radius: 2px;
}
#DkMobileEditPanel QSlider::sub-page:horizontal, #DkMobileCropBar QSlider::sub-page:horizontal {
    background: #00ccff;
    border-radius: 2px;
}
#DkMobileEditPanel QSlider[bipolar="true"]::sub-page:horizontal, #DkMobileCropBar QSlider[bipolar="true"]::sub-page:horizontal {
    background: #6e6e6e;
}
#DkMobileEditPanel QSlider::handle:horizontal, #DkMobileCropBar QSlider::handle:horizontal {
    background: #f0f0f0;
    width: 26px;
    height: 26px;
    margin: -11px 0px;
    border-radius: 13px;
}
#DkMobileEditPanel QProgressBar {
    background: #6e6e6e;
    border: none;
    border-radius: 3px;
    max-height: 6px;
    min-height: 6px;
}
#DkMobileEditPanel QProgressBar::chunk {
    background: #00ccff;
    border-radius: 3px;
}
#DkMobileCornerButton {
    background-color: rgba(40, 40, 40, 200);
    border: none;
    border-radius: 26px;
}
)";

const char *menuStyleSheet = R"(
QMenu {
    background-color: #2b2b2b;
    color: #f0f0f0;
    border: 1px solid #555555;
    font-size: 17px;
    padding: 6px 0px;
}
QMenu::item {
    padding: 13px 34px 13px 22px;
    background: transparent;
}
QMenu::item:selected {
    background-color: #444444;
}
QMenu::item:disabled {
    color: #7a7a7a;
}
QMenu::separator {
    height: 1px;
    background: #555555;
    margin: 6px 0px;
}
QMenu::indicator {
    width: 0px;
}
)";

QIcon barIcon(const QString &name, const QColor &col = iconColor)
{
    return DkImage::loadIcon(":/nomacs/img/" + name + ".svg", col);
}
}

// DkMobileMenuButton --------------------------------------------------------------------
DkMobileMenuButton::DkMobileMenuButton(QWidget *parent)
    : QAbstractButton(parent)
{
    setObjectName("DkMobileMenuButton");
    setCursor(Qt::ArrowCursor);
    setFocusPolicy(Qt::NoFocus);
    setToolTip(tr("Menu"));
}

void DkMobileMenuButton::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);

    // a triangle pointing down with round corners
    // drawn as small as the title next to it, the button itself stays finger sized
    const qreal s = qMin(qMin(width(), height()), 24);
    const QPointF c(width() / 2.0, height() / 2.0);
    const qreal w = s * 0.46;
    const qreal h = s * 0.36;

    QPolygonF tri;
    tri << QPointF(c.x() - w / 2, c.y() - h / 2) << QPointF(c.x() + w / 2, c.y() - h / 2)
        << QPointF(c.x(), c.y() + h / 2);

    QPainterPath path;
    path.addPolygon(tri);
    path.closeSubpath();

    // dark body with a bright rim: readable on any image
    // both are translucent like the bar, so each is one shape (no overlapping strokes)
    auto grown = [&path](qreal width) {
        QPainterPathStroker stroker;
        stroker.setWidth(width);
        stroker.setCapStyle(Qt::RoundCap);
        stroker.setJoinStyle(Qt::RoundJoin);
        return stroker.createStroke(path).united(path);
    };

    const QPainterPath body = grown(s * 0.13);
    const QPainterPath rim = grown(s * 0.19).subtracted(body);

    p.setPen(Qt::NoPen);
    p.fillPath(rim, QColor(255, 255, 255, 140));
    p.fillPath(body, isDown() ? QColor(0, 204, 255) : QColor(40, 40, 40, 209));
}

namespace
{
// the viewport below grabs these gestures and would zoom or pan the image:
// an overlay grabs them itself and swallows them
void grabViewGestures(QWidget *w)
{
    w->grabGesture(Qt::PinchGesture);
    w->grabGesture(Qt::PanGesture);
    w->grabGesture(Qt::SwipeGesture);
}

// keys typed while an overlay is open must not trigger the shortcuts of the window (zoom, panels, next image...)
bool swallowShortcut(QEvent *event)
{
    if (event->type() == QEvent::ShortcutOverride) {
        event->accept();
        return true;
    }
    return false;
}

bool swallowGesture(QEvent *event)
{
    if (event->type() == QEvent::Gesture) {
        auto *ge = static_cast<QGestureEvent *>(event);
        const auto gestures = ge->gestures();
        for (QGesture *g : gestures)
            ge->accept(g);
        ge->accept();
        return true;
    }
    if (event->type() == QEvent::GestureOverride) {
        event->accept();
        return true;
    }
    return false;
}
}

// DkMobileDrawOverlay --------------------------------------------------------------------
DkMobileDrawOverlay::DkMobileDrawOverlay(QWidget *parent)
    : QWidget(parent)
{
    setCursor(Qt::CrossCursor);
    setFocusPolicy(Qt::StrongFocus);
    grabViewGestures(this);
    mColor = color();
    mPenWidth = penWidth();
    hide();
}

void DkMobileDrawOverlay::setBrush(const QColor &color, qreal width)
{
    mColor = color;
    mPenWidth = width;
    update();
}

qreal DkMobileDrawOverlay::brushWidth() const
{
    return mPenWidth;
}

void DkMobileDrawOverlay::setLocked(bool locked)
{
    mLocked = locked;
    if (locked)
        mDrawing = false;
}

// nothing may reach the viewport while drawing: the image keeps its zoom
bool DkMobileDrawOverlay::event(QEvent *event)
{
    if (swallowGesture(event) || swallowShortcut(event))
        return true;

    if (event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease) {
        event->accept();
        return true;
    }

    return QWidget::event(event);
}

void DkMobileDrawOverlay::mouseDoubleClickEvent(QMouseEvent *event)
{
    mousePressEvent(event); // a fast second stroke
    event->accept();
}

void DkMobileDrawOverlay::wheelEvent(QWheelEvent *event)
{
    event->accept();
}

QColor DkMobileDrawOverlay::color()
{
    return QColor(255, 0, 0);
}

qreal DkMobileDrawOverlay::penWidth()
{
    return 5.0;
}

void DkMobileDrawOverlay::clear()
{
    mStrokes.clear();
    mDrawing = false;
    update();
    emit strokesChanged();
}

void DkMobileDrawOverlay::undoStroke()
{
    if (mStrokes.isEmpty())
        return;

    mStrokes.removeLast();
    update();
    emit strokesChanged();
}

bool DkMobileDrawOverlay::isEmpty() const
{
    return mStrokes.isEmpty();
}

const QVector<QPolygonF> &DkMobileDrawOverlay::strokes() const
{
    return mStrokes;
}

void DkMobileDrawOverlay::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(mColor, mPenWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));

    for (const QPolygonF &s : std::as_const(mStrokes)) {
        if (s.size() == 1)
            p.drawPoint(s.first());
        else
            p.drawPolyline(s);
    }
}

void DkMobileDrawOverlay::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || mLocked)
        return;

    mStrokes.append(QPolygonF() << event->position());
    mDrawing = true;
    update();
    emit strokesChanged();
}

void DkMobileDrawOverlay::mouseMoveEvent(QMouseEvent *event)
{
    if (!mDrawing || mStrokes.isEmpty())
        return;

    mStrokes.last() << event->position();
    update();
}

void DkMobileDrawOverlay::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton)
        mDrawing = false;
}

// DkMobileTextOverlay --------------------------------------------------------------------
DkMobileTextOverlay::DkMobileTextOverlay(QWidget *parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_AcceptTouchEvents);
    setCursor(Qt::SizeAllCursor);
    setFocusPolicy(Qt::StrongFocus);
    grabViewGestures(this);
    hide();
}

void DkMobileTextOverlay::reset()
{
    mText.clear();
    mCenter = QPointF(width() / 2.0, height() * 0.4);
    mScale = 1.0;
    mRotation = 0.0;
    mTouchPoints = 0;
    update();
}

void DkMobileTextOverlay::setText(const QString &text)
{
    mText = text;
    update();
}

QString DkMobileTextOverlay::text() const
{
    return mText;
}

void DkMobileTextOverlay::setBackgroundOpacity(qreal opacity)
{
    mBgOpacity = qBound(0.0, opacity, 1.0);
    update();
}

qreal DkMobileTextOverlay::backgroundOpacity() const
{
    return mBgOpacity;
}

QPointF DkMobileTextOverlay::center() const
{
    return mCenter;
}

qreal DkMobileTextOverlay::scale() const
{
    return mScale;
}

qreal DkMobileTextOverlay::rotation() const
{
    return mRotation;
}

void DkMobileTextOverlay::paintLabel(QPainter &p, const QString &text, qreal backgroundOpacity)
{
    if (text.isEmpty())
        return;

    QFont f = p.font();
    f.setPixelSize(30);
    f.setBold(true);
    p.setFont(f);

    const QFontMetricsF fm(f);
    QRectF tr = fm.boundingRect(QRectF(), Qt::AlignCenter, text);
    tr.moveCenter(QPointF(0, 0));
    const QRectF box = tr.adjusted(-14, -7, 14, 7);

    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, qRound(255 * qBound(0.0, backgroundOpacity, 1.0))));
    p.drawRoundedRect(box, 7, 7);
    p.setPen(Qt::white);
    p.drawText(tr, Qt::AlignCenter, text);
}

void DkMobileTextOverlay::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.translate(mCenter);
    p.rotate(mRotation);
    p.scale(mScale, mScale);
    paintLabel(p, mText, mBgOpacity);
}

void DkMobileTextOverlay::scaleBy(qreal factor)
{
    mScale = qBound(0.3, mScale * factor, 15.0);
}

bool DkMobileTextOverlay::event(QEvent *event)
{
    // the image keeps its zoom while the label is placed
    if (swallowGesture(event) || swallowShortcut(event))
        return true;

    // no text is typed into this layer: with the focus here an on-screen keyboard has to go
    if (event->type() == QEvent::InputMethodQuery) {
        auto *query = static_cast<QInputMethodQueryEvent *>(event);
        if (query->queries() & Qt::ImEnabled)
            query->setValue(Qt::ImEnabled, false);
        query->accept();
        return true;
    }

    if (event->type() == QEvent::KeyPress) {
        emit keyTyped(static_cast<QKeyEvent *>(event)); // typing goes on in the text field
        event->accept();
        return true;
    }
    if (event->type() == QEvent::KeyRelease) {
        event->accept();
        return true;
    }

    switch (event->type()) {
    case QEvent::TouchBegin:
    case QEvent::TouchUpdate: {
        if (event->type() == QEvent::TouchBegin)
            emit placingStarted();

        auto *te = static_cast<QTouchEvent *>(event);

        QVector<QPointF> pts;
        for (const QEventPoint &pt : te->points()) {
            if (pt.state() != QEventPoint::Released)
                pts << pt.position();
        }

        if (pts.size() == 1) {
            if (mTouchPoints == 1)
                mCenter += pts[0] - mLastPos;
            mLastPos = pts[0];
        } else if (pts.size() >= 2) {
            const QLineF l(pts[0], pts[1]);
            const QPointF mid = l.center();
            const qreal dist = qMax(1.0, l.length());
            const qreal angle = qRadiansToDegrees(qAtan2(l.dy(), l.dx()));

            if (mTouchPoints >= 2) {
                mCenter += mid - mLastPos;
                scaleBy(dist / mLastDist);

                qreal da = angle - mLastAngle;
                if (da > 180)
                    da -= 360;
                else if (da < -180)
                    da += 360;
                mRotation += da;
            }
            mLastPos = mid;
            mLastDist = dist;
            mLastAngle = angle;
        }
        mTouchPoints = pts.size();

        // keep it reachable
        mCenter.setX(qBound(0.0, mCenter.x(), qreal(width())));
        mCenter.setY(qBound(0.0, mCenter.y(), qreal(height())));

        update();
        event->accept();
        return true;
    }
    case QEvent::TouchEnd:
    case QEvent::TouchCancel:
        mTouchPoints = 0;
        event->accept();
        return true;
    default:
        break;
    }

    return QWidget::event(event);
}

// mouse: drag moves, the wheel scales, shift + wheel rotates
void DkMobileTextOverlay::mousePressEvent(QMouseEvent *event)
{
    emit placingStarted();
    mLastMouse = event->position();
    event->accept();
}

void DkMobileTextOverlay::mouseDoubleClickEvent(QMouseEvent *event)
{
    // not a zoom of the image
    mLastMouse = event->position();
    event->accept();
}

void DkMobileTextOverlay::mouseMoveEvent(QMouseEvent *event)
{
    if (!(event->buttons() & Qt::LeftButton))
        return;

    mCenter += event->position() - mLastMouse;
    mLastMouse = event->position();
    update();
}

void DkMobileTextOverlay::wheelEvent(QWheelEvent *event)
{
    const qreal steps = (event->angleDelta().y() + event->angleDelta().x()) / 120.0;

    if (event->modifiers() & Qt::ShiftModifier)
        mRotation += steps * 5.0;
    else
        scaleBy(qPow(1.1, steps));

    update();
    event->accept();
}

// DkMobileSlider --------------------------------------------------------------------
DkMobileSlider::DkMobileSlider(const QString &title, int min, int max, int value, QWidget *parent)
    : QWidget(parent)
{
    auto *titleLabel = new QLabel(title, this);

    mValueLabel = new QLabel(this);
    mValueLabel->setObjectName("DkMobileSliderValue");
    mValueLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);

    mSlider = new QSlider(Qt::Horizontal, this);
    mSlider->setRange(min, max);
    mSlider->setProperty("bipolar", min < 0); // zero in the middle: no fill from the left
    mSlider->setValue(value);
    mSlider->setPageStep(qMax(1, (max - min) / 20));
    mSlider->setFocusPolicy(Qt::NoFocus);

    connect(mSlider, &QSlider::valueChanged, this, [this](int val) {
        updateText();
        emit valueChanged(val);
    });

    auto *textLayout = new QHBoxLayout();
    textLayout->setContentsMargins(0, 0, 0, 0);
    textLayout->addWidget(titleLabel);
    textLayout->addWidget(mValueLabel);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addLayout(textLayout);
    layout->addWidget(mSlider);

    updateText();
}

void DkMobileSlider::setValueText(const std::function<QString(int)> &text)
{
    mText = text;
    updateText();
}

int DkMobileSlider::value() const
{
    return mSlider->value();
}

void DkMobileSlider::updateText()
{
    const int val = mSlider->value();
    if (mText)
        mValueLabel->setText(mText(val));
    else
        mValueLabel->setText((val > 0 && mSlider->minimum() < 0 ? "+" : "") + QString::number(val));
}

// DkMobileEditPanel --------------------------------------------------------------------
DkMobileEditPanel::DkMobileEditPanel(QWidget *parent)
    : QFrame(parent)
{
    setObjectName("DkMobileEditPanel");
    setCursor(Qt::ArrowCursor);

    mTitle = new QLabel(this);
    mTitle->setObjectName("DkMobilePanelTitle");

    auto *cancel = new QToolButton(this);
    cancel->setIcon(barIcon("close"));
    cancel->setIconSize(QSize(22, 22));
    cancel->setFixedSize(48, 44);
    cancel->setToolTip(tr("Discard"));
    cancel->setFocusPolicy(Qt::NoFocus);
    connect(cancel, &QToolButton::clicked, this, &DkMobileEditPanel::rejected);

    auto *apply = new QToolButton(this);
    apply->setIcon(barIcon("check", QColor(0, 204, 255)));
    apply->setIconSize(QSize(26, 26));
    apply->setFixedSize(48, 44);
    apply->setToolTip(tr("Apply"));
    apply->setFocusPolicy(Qt::NoFocus);
    connect(apply, &QToolButton::clicked, this, &DkMobileEditPanel::accepted);

    auto *header = new QHBoxLayout();
    header->setContentsMargins(0, 0, 0, 0);
    header->addWidget(mTitle, 1);
    header->addWidget(cancel);
    header->addWidget(apply);

    mSliderLayout = new QVBoxLayout();
    mSliderLayout->setContentsMargins(0, 0, 8, 0);
    mSliderLayout->setSpacing(4);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(18, 8, 8, 10);
    layout->setSpacing(2);
    layout->addLayout(header);
    layout->addLayout(mSliderLayout);
}

void DkMobileEditPanel::setTitle(const QString &title)
{
    mTitle->setText(title);
}

void DkMobileEditPanel::clearSliders()
{
    for (auto *s : std::as_const(mSliders)) {
        mSliderLayout->removeWidget(s);
        s->hide();
        s->deleteLater();
    }
    mSliders.clear();
}

DkMobileSlider *DkMobileEditPanel::addSlider(const QString &title, int min, int max, int value)
{
    auto *s = new DkMobileSlider(title, min, max, value, this);
    mSliderLayout->addWidget(s);
    mSliders << s;
    s->show();
    return s;
}

// DkMobileUi --------------------------------------------------------------------
bool DkMobileUi::isPhoneScreen()
{
    const QScreen *screen = QGuiApplication::primaryScreen();
    if (!screen)
        return false;

    // a phone panel is less than about 9 cm wide, a tablet or monitor is not
    const QSizeF mm = screen->physicalSize();
    const qreal shortSide = qMin(mm.width(), mm.height());

    return shortSide > 20 && shortSide < 95;
}

DkMobileUi::DkMobileUi(DkNoMacs *window)
    : QObject(window)
    , mWindow(window)
{
    mCentral = window->getTabWidget();
    Q_ASSERT(mCentral);
    mViewport = mCentral->getViewPort();
    Q_ASSERT(mViewport);

    createBar();
    createCropBar();
    createDrawBar();
    createTextBar();

    mPanel = new DkMobileEditPanel(mCentral);
    mPanel->setStyleSheet(mobileStyleSheet);
    mPanel->hide();
    connect(mPanel, &DkMobileEditPanel::accepted, this, [this] {
        closeTool(true);
    });
    connect(mPanel, &DkMobileEditPanel::rejected, this, [this] {
        closeTool(false);
    });

    createMenu();

    // leaves the settings and other full pages, they have no tab bar here
    mCloseButton = new QToolButton(mCentral);
    mCloseButton->setObjectName("DkMobileCornerButton");
    mCloseButton->setStyleSheet(mobileStyleSheet);
    mCloseButton->setIcon(barIcon("close"));
    mCloseButton->setIconSize(QSize(22, 22));
    mCloseButton->setCursor(Qt::ArrowCursor);
    mCloseButton->setFocusPolicy(Qt::NoFocus);
    mCloseButton->hide();
    connect(mCloseButton, &QToolButton::clicked, mCentral, [this] {
        mCentral->removeTab();
    });

    DkActionManager &am = DkActionManager::instance();

    connect(mCentral, &DkCentralWidget::viewChangedSignal, this, [this](int mode) {
        mTabMode = mode;
        if (mode != DkTabInfo::tab_single_image && mode != DkTabInfo::tab_empty)
            closeTool(true);
        updateChrome();
    });
    connect(mCentral, &DkCentralWidget::imageUpdatedSignal, this, [this](QSharedPointer<DkImageContainerT> img) {
        // another image: the open adjustment stays with the old one
        if (mTool != tool_none && (!img || img->filePath() != mToolFile))
            closeTool(true);
        updateEnabled();
    });
    connect(mViewport, &DkViewPort::tappedSignal, this, [this] {
        if (mTool != tool_none || mCropActive)
            return;
        mBarsHidden = !mBarsHidden;
        updateChrome();
    });
    connect(am.action(DkActionManager::edit_crop), &QAction::changed, this, &DkMobileUi::updateEnabled);

    mCentral->installEventFilter(this);
    mWindow->installEventFilter(this); // fullscreen

    // the crop action is synced silently with its widget, so we watch the widget
    mViewport->getController()->getCropWidget()->installEventFilter(this);

    updateEnabled();
    updateChrome();
}

QToolButton *DkMobileUi::addBarButton(QBoxLayout *layout, const QString &icon, const QString &tip, bool group)
{
    auto *b = new QToolButton(layout->parentWidget());
    b->setIcon(barIcon(icon, group ? iconColorGroup : iconColor));
    b->setIconSize(QSize(iconSize, iconSize));
    b->setToolTip(tip);
    b->setFocusPolicy(Qt::NoFocus);
    b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    b->setMinimumWidth(30);
    layout->addWidget(b, 1);
    return b;
}

QToolButton *DkMobileUi::addActionButton(QBoxLayout *layout, const QString &icon, QAction *action)
{
    QString tip = action->text();
    tip.remove('&');

    QToolButton *b = addBarButton(layout, icon, tip);
    connect(b, &QToolButton::clicked, action, [action] {
        action->trigger();
    });
    connect(action, &QAction::changed, b, [b, action] {
        b->setEnabled(action->isEnabled());
    });
    b->setEnabled(action->isEnabled());
    return b;
}

void DkMobileUi::createBar()
{
    DkActionManager &am = DkActionManager::instance();

    mBar = new QFrame(mCentral);
    mBar->setObjectName("DkMobileBar");
    mBar->setStyleSheet(mobileStyleSheet);
    mBar->setCursor(Qt::ArrowCursor);

    auto *layout = new QHBoxLayout(mBar);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    // file and geometry
    auto *left = new QHBoxLayout();
    left->setContentsMargins(2, 4, 2, 4);
    left->setSpacing(0);
    layout->addLayout(left, 4);

    addActionButton(left, "trash", am.action(DkActionManager::edit_delete));
    addActionButton(left, "rotate-cc", am.action(DkActionManager::edit_rotate_ccw));
    addActionButton(left, "rotate-cw", am.action(DkActionManager::edit_rotate_cw));
    addActionButton(left, "crop", am.action(DkActionManager::edit_crop));

    // adjustments with sliders
    auto *group = new QFrame(mBar);
    group->setObjectName("DkMobileBarGroup");
    layout->addWidget(group, 4);

    auto *groupLayout = new QHBoxLayout(group);
    groupLayout->setContentsMargins(2, 4, 2, 4);
    groupLayout->setSpacing(0);

    const struct {
        const char *icon;
        int tool;
    } tools[] = {
        {"sliders", tool_adjust},
        {"exposure", tool_exposure},
        {"sharpen", tool_sharpen},
        {"blur", tool_blur},
    };

    for (const auto &t : tools) {
        QToolButton *b = addBarButton(groupLayout, t.icon, toolName(t.tool), true);
        b->setCheckable(true);
        const int tool = t.tool;
        connect(b, &QToolButton::clicked, this, [this, tool] {
            toggleTool(tool);
        });
        mToolButtons << b;
    }

    auto *right = new QHBoxLayout();
    right->setContentsMargins(2, 4, 2, 4);
    right->setSpacing(0);
    layout->addLayout(right, 1);

    mSaveButton = addBarButton(right, "save", tr("Save"));
    connect(mSaveButton, &QToolButton::clicked, this, &DkMobileUi::showSaveMenu);
}

void DkMobileUi::createCropBar()
{
    mCropBar = new QFrame(mCentral);
    mCropBar->setObjectName("DkMobileCropBar");
    mCropBar->setStyleSheet(mobileStyleSheet);
    mCropBar->setCursor(Qt::ArrowCursor);
    mCropBar->hide();

    auto *layout = new QHBoxLayout(mCropBar);
    layout->setContentsMargins(2, 4, 2, 4);
    layout->setSpacing(0);

    QToolButton *cancel = addBarButton(layout, "close", tr("Cancel"));
    cancel->setIconSize(QSize(22, 22));
    connect(cancel, &QToolButton::clicked, this, [] {
        QAction *crop = DkActionManager::instance().action(DkActionManager::edit_crop);
        if (crop->isChecked())
            crop->trigger();
    });

    mRatioButton = addBarButton(layout, "crop", tr("Aspect Ratio"));
    mRatioButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    mRatioButton->setIconSize(QSize(22, 22));
    connect(mRatioButton, &QToolButton::clicked, this, &DkMobileUi::nextCropRatio);

    QToolButton *apply = addBarButton(layout, "check", tr("Crop"));
    apply->setIcon(barIcon("check", QColor(0, 204, 255)));
    connect(apply, &QToolButton::clicked, this, [this] {
        mViewport->getController()->getCropWidget()->crop();
    });
}

void DkMobileUi::createDrawBar()
{
    mDrawOverlay = new DkMobileDrawOverlay(mViewport);

    mDrawBar = new QFrame(mCentral);
    mDrawBar->setObjectName("DkMobileCropBar"); // same look
    mDrawBar->setStyleSheet(mobileStyleSheet);
    mDrawBar->setCursor(Qt::ArrowCursor);
    mDrawBar->hide();

    auto *layout = new QHBoxLayout(mDrawBar);
    layout->setContentsMargins(2, 4, 2, 4);
    layout->setSpacing(0);

    QToolButton *cancel = addBarButton(layout, "close", tr("Cancel"));
    cancel->setIconSize(QSize(22, 22));
    connect(cancel, &QToolButton::clicked, this, [this] {
        finishDraw(false);
    });

    mDrawUndoButton = addBarButton(layout, "edit-undo", tr("Remove Last Stroke"));
    mDrawUndoButton->setEnabled(false);
    connect(mDrawUndoButton, &QToolButton::clicked, mDrawOverlay, &DkMobileDrawOverlay::undoStroke);
    connect(mDrawOverlay, &DkMobileDrawOverlay::strokesChanged, this, [this] {
        mDrawUndoButton->setEnabled(!mDrawOverlay->isEmpty());
    });

    mDrawApplyButton = addBarButton(layout, "check", tr("Apply"));
    mDrawApplyButton->setIcon(barIcon("check", QColor(0, 204, 255)));
    connect(mDrawApplyButton, &QToolButton::clicked, this, [this] {
        finishDraw(true);
    });

    // the progress of the eraser, shown above the bar while the model works
    mErasePanel = new QFrame(mCentral);
    mErasePanel->setObjectName("DkMobileEditPanel"); // same look
    mErasePanel->setStyleSheet(mobileStyleSheet);
    mErasePanel->setCursor(Qt::ArrowCursor);
    mErasePanel->hide();

    mEraseLabel = new QLabel(mErasePanel);
    mEraseProgress = new QProgressBar(mErasePanel);
    mEraseProgress->setRange(0, 1000);
    mEraseProgress->setTextVisible(false);

    auto *eraseLayout = new QVBoxLayout(mErasePanel);
    eraseLayout->setContentsMargins(18, 10, 18, 14);
    eraseLayout->setSpacing(8);
    eraseLayout->addWidget(mEraseLabel);
    eraseLayout->addWidget(mEraseProgress);

    // the model reports no progress: the bar follows the clock and the duration of the last run
    mEraseTimer = new QTimer(this);
    mEraseTimer->setInterval(200);
    connect(mEraseTimer, &QTimer::timeout, this, [this] {
        const qreal sec = mEraseClock.elapsed() / 1000.0;
        mEraseProgress->setValue(qMin(970, qRound(1000.0 * sec / mEraseExpected)));
        mEraseLabel->setText((DkMobileEraser::isLoaded() ? tr("Erasing… %1 s") : tr("Loading the model… %1 s")).arg(qRound(sec)));
    });

    mEraseRelease = new QTimer(this);
    mEraseRelease->setSingleShot(true);
    mEraseRelease->setInterval(600000); // loading it again takes long
    connect(mEraseRelease, &QTimer::timeout, this, [] {
        DkMobileEraser::releaseModel();
    });
}

void DkMobileUi::startDraw()
{
    if (mDrawActive)
        return;

    mEraseMode = false;
    mDrawOverlay->setBrush(DkMobileDrawOverlay::color(), DkMobileDrawOverlay::penWidth());
    beginDraw();
}

void DkMobileUi::startErase()
{
    if (mDrawActive || mCropActive || mViewport->getImage().isNull())
        return;

    if (DkMobileEraser::modelPath().isEmpty()) {
        const QStringList paths = DkMobileEraser::modelSearchPaths();
        mViewport->getController()->setInfo(tr("The erase model is not installed:\n%1").arg(paths.value(paths.size() > 1 ? 1 : 0)),
                                            6000);
        return;
    }

    // a wide translucent brush: the object stays visible below the paint
    mEraseMode = true;
    mDrawOverlay->setBrush(QColor(255, 40, 40, 115), 17.0);
    beginDraw();

    // the model loads while the user paints
    mEraseRelease->stop();
    if (!DkMobileEraser::isLoaded()) {
        mEraseLoadClock.start();
        auto *watcher = new QFutureWatcher<void>(this);
        connect(watcher, &QFutureWatcher<void>::finished, this, [this, watcher] {
            watcher->deleteLater();
            if (DkMobileEraser::isLoaded())
                mEraseLoadSeconds = qBound(1.0, mEraseLoadClock.elapsed() / 1000.0, 120.0);
        });
        watcher->setFuture(QtConcurrent::run([] {
            DkMobileEraser::preload();
        }));
    }
}

void DkMobileUi::beginDraw()
{
    if (mDrawActive || mCropActive || mViewport->getImage().isNull())
        return;

    closeTool(true);

    mDrawOverlay->setLocked(false);
    mDrawApplyButton->setToolTip(mEraseMode ? tr("Erase") : tr("Apply"));
    mDrawOverlay->clear();
    mDrawOverlay->setGeometry(mViewport->rect());
    mDrawOverlay->show();
    mDrawOverlay->raise();
    mDrawOverlay->setFocus(); // keys end here, not in the shortcuts of the window
    mDrawActive = true;
    updateChrome();
}

void DkMobileUi::finishDraw(bool apply)
{
    if (!mDrawActive)
        return;

    if (mEraseRunning) {
        if (apply)
            return; // already at work
        cancelErase();
    }

    QSharedPointer<DkImageContainerT> imgC = mCentral->getCurrentImage();

    if (mEraseMode) {
        if (apply && !mDrawOverlay->isEmpty() && imgC) {
            runErase(); // ends the tool when the model is done
            return;
        }
        endDraw();
        return;
    }

    if (apply && !mDrawOverlay->isEmpty() && imgC) {
        QImage img = mViewport->getImage();

        // QPainter does not paint on indexed images, gray ones would lose the color
        if (img.format() != QImage::Format_RGB32 && img.format() != QImage::Format_ARGB32
            && img.format() != QImage::Format_ARGB32_Premultiplied)
            img = img.convertToFormat(img.hasAlphaChannel() ? QImage::Format_ARGB32 : QImage::Format_RGB32);

        // screen -> image: the view cannot change while the overlay is shown
        const QPointF o = mViewport->mapToImagePixel(QPointF(0, 0));
        const QPointF x = mViewport->mapToImagePixel(QPointF(100, 0));
        const qreal scale = QLineF(o, x).length() / 100.0;

        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(DkMobileDrawOverlay::color(),
                      qMax(1.0, DkMobileDrawOverlay::penWidth() * scale),
                      Qt::SolidLine,
                      Qt::RoundCap,
                      Qt::RoundJoin));

        for (const QPolygonF &s : mDrawOverlay->strokes()) {
            QPolygonF mapped;
            for (const QPointF &pt : s)
                mapped << mViewport->mapToImagePixel(pt);

            if (mapped.size() == 1)
                p.drawPoint(mapped.first());
            else
                p.drawPolyline(mapped);
        }
        p.end();

        imgC->setImage(img, tr("Draw"));
        mViewport->setEditedImage(imgC);
    }

    endDraw();
}

void DkMobileUi::endDraw()
{
    if (mEraseMode && !mEraseRunning)
        mEraseRelease->start(); // also frees a model that was loaded but not used

    mDrawOverlay->hide();
    mDrawOverlay->setLocked(false);
    mDrawOverlay->clear();
    mDrawActive = false;
    mEraseMode = false;
    updateChrome();
}

void DkMobileUi::runErase()
{
    QSharedPointer<DkImageContainerT> imgC = mCentral->getCurrentImage();
    QImage img = mViewport->getImage();
    if (!imgC || img.isNull() || mEraseRunning)
        return;

    if (img.format() != QImage::Format_RGB32 && img.format() != QImage::Format_ARGB32)
        img = img.convertToFormat(img.hasAlphaChannel() ? QImage::Format_ARGB32 : QImage::Format_RGB32);

    // screen -> image: the view cannot change while the overlay is shown
    const QPointF o = mViewport->mapToImagePixel(QPointF(0, 0));
    const QPointF x = mViewport->mapToImagePixel(QPointF(100, 0));
    const qreal scale = QLineF(o, x).length() / 100.0;

    QVector<QPolygonF> strokes;
    QRectF box;
    for (const QPolygonF &s : mDrawOverlay->strokes()) {
        QPolygonF mapped;
        for (const QPointF &pt : s)
            mapped << mViewport->mapToImagePixel(pt);
        strokes << mapped;
        box = box.united(mapped.boundingRect().adjusted(-0.5, -0.5, 0.5, 0.5));
    }

    // the mask is a bit wider than the paint: the rim and the shadow of an object would leave a ghost
    const qreal brush = qMax(1.0, mDrawOverlay->brushWidth() * scale);
    const qreal grow = qMax(4.0, 0.03 * qMax(box.width() + brush, box.height() + brush));
    const qreal width = brush + 2.0 * grow;

    QImage mask(img.size(), QImage::Format_Grayscale8);
    mask.fill(0);
    QPainter p(&mask);
    p.setPen(QPen(Qt::white, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    for (const QPolygonF &s : std::as_const(strokes)) {
        if (s.size() == 1)
            p.drawPoint(s.first());
        else
            p.drawPolyline(s);
    }
    p.end();

    const qreal r = width / 2.0 + 1.0;
    const QRect bounds = box.adjusted(-r, -r, r, r).toAlignedRect().intersected(img.rect());
    if (bounds.isEmpty()) {
        endDraw();
        return;
    }

    const int job = ++mEraseJob;
    mEraseRunning = true;
    mEraseRelease->stop();
    mDrawOverlay->setLocked(true);
    mEraseClock.start();
    // the model may still be loading: the rest of that comes on top
    mEraseWaitedForModel = !DkMobileEraser::isLoaded();
    mEraseExpected = mEraseSeconds;
    if (mEraseWaitedForModel) {
        const qreal loading = mEraseLoadClock.isValid() ? mEraseLoadClock.elapsed() / 1000.0 : 0.0;
        mEraseExpected += qMax(2.0, mEraseLoadSeconds - loading);
    }
    mEraseProgress->setValue(0);
    mEraseLabel->setText((mEraseWaitedForModel ? tr("Loading the model… %1 s") : tr("Erasing… %1 s")).arg(0));
    mEraseTimer->start();
    updateChrome();

    struct Result {
        QImage img;
        QString error;
    };

    auto *watcher = new QFutureWatcher<Result>(this);
    connect(watcher, &QFutureWatcher<Result>::finished, this, [this, watcher, job] {
        const Result res = watcher->result();
        watcher->deleteLater();
        eraseFinished(job, res.img, res.error);
    });
    watcher->setFuture(QtConcurrent::run([img, mask, bounds] {
        Result res;
        res.img = DkMobileEraser::erase(img, mask, bounds, &res.error);
        return res;
    }));
}

void DkMobileUi::eraseFinished(int job, const QImage &result, const QString &error)
{
    mEraseRelease->start();

    if (job != mEraseJob || !mEraseRunning)
        return; // cancelled meanwhile

    mEraseRunning = false;
    mEraseTimer->stop();
    if (!mEraseWaitedForModel && !result.isNull())
        mEraseSeconds = qBound(3.0, mEraseClock.elapsed() / 1000.0, 120.0);

    QSharedPointer<DkImageContainerT> imgC = mCentral->getCurrentImage();

    if (!result.isNull() && imgC && mDrawActive) {
        imgC->setImage(result, tr("Erase"));
        mViewport->setEditedImage(imgC);
    } else if (!error.isEmpty()) {
        mViewport->getController()->setInfo(tr("Erase failed: %1").arg(error), 6000);
    }

    endDraw();
}

void DkMobileUi::cancelErase()
{
    if (!mEraseRunning)
        return;

    DkMobileEraser::cancel();
    mEraseJob++; // the result of the running job is dropped
    mEraseRunning = false;
    mEraseTimer->stop();
}

void DkMobileUi::createTextBar()
{
    mTextOverlay = new DkMobileTextOverlay(mViewport);

    // The text is typed in a window of its own. Qt's Wayland text input is only switched off when a window
    // loses the keyboard focus, not when the focus moves away from a text field inside of a window: with the
    // field in the main window an on-screen keyboard would stay while the label is placed.
    // The window covers the image (transparent but for the text field) so that a touch beside the field
    // arrives here and we can close it while it still has the focus. If the focus is gone first, Qt
    // switches text input on again for the main window and the keyboard stays as well.
    mTextDialog = new QDialog(mWindow, Qt::Dialog | Qt::FramelessWindowHint);
    mTextDialog->setObjectName("DkMobileTextDialog");
    mTextDialog->setAttribute(Qt::WA_TranslucentBackground);
    mTextDialog->setAttribute(Qt::WA_AcceptTouchEvents);
    mTextDialog->setStyleSheet("QDialog#DkMobileTextDialog {background: transparent;}");
    mTextDialog->installEventFilter(this);

    mTextEdit = new QLineEdit(mTextDialog);
    mTextEdit->setObjectName("DkMobileTextEdit");
    mTextEdit->setPlaceholderText(tr("Type text…"));
    mTextEdit->setStyleSheet(
        "QLineEdit#DkMobileTextEdit {background-color: rgba(40, 40, 40, 235); color: #ffffff; border: none; min-height: 36px;"
        "border-bottom: 2px solid #00ccff; padding: 6px 12px; font-size: 18px;}");

    auto *dialogLayout = new QVBoxLayout(mTextDialog);
    dialogLayout->setContentsMargins(12, 0, 12, 0);
    dialogLayout->addStretch(2); // above the label and an on-screen keyboard
    dialogLayout->addWidget(mTextEdit);
    dialogLayout->addStretch(7);

    connect(mTextEdit, &QLineEdit::textChanged, mTextOverlay, &DkMobileTextOverlay::setText);
    connect(mTextOverlay, &DkMobileTextOverlay::keyTyped, this, [this](QKeyEvent *event) {
        if (event->key() == Qt::Key_Escape) {
            finishText(false);
            return;
        }
        // only keys that type something, not a lone Shift or an arrow key
        if (event->text().isEmpty())
            return;
        // a hardware keyboard: typing goes on in the text field
        showTextInput();
        QCoreApplication::sendEvent(mTextEdit, event);
    });
    // done typing: the text window closes and takes an on-screen keyboard with it
    connect(mTextEdit, &QLineEdit::returnPressed, mTextDialog, &QWidget::hide);

    mTextBar = new QFrame(mCentral);
    mTextBar->setObjectName("DkMobileCropBar"); // same look
    mTextBar->setStyleSheet(mobileStyleSheet);
    mTextBar->setCursor(Qt::ArrowCursor);
    mTextBar->hide();

    auto *layout = new QHBoxLayout(mTextBar);
    layout->setContentsMargins(2, 4, 2, 4);
    layout->setSpacing(0);

    QToolButton *cancel = addBarButton(layout, "close", tr("Cancel"));
    cancel->setIconSize(QSize(22, 22));
    connect(cancel, &QToolButton::clicked, this, [this] {
        finishText(false);
    });

    // back to typing
    auto *edit = new QToolButton(mTextBar);
    edit->setText("Aa");
    edit->setToolTip(tr("Edit Text"));
    edit->setFocusPolicy(Qt::NoFocus);
    edit->setStyleSheet("QToolButton {color: #c8c8c8; font-size: 18px; font-weight: bold; padding: 0px 10px;}");
    layout->addWidget(edit);
    connect(edit, &QToolButton::clicked, this, &DkMobileUi::showTextInput);

    // opacity of the black box behind the text
    mTextOpacity = new QSlider(Qt::Horizontal, mTextBar);
    mTextOpacity->setRange(0, 100);
    mTextOpacity->setValue(100);
    mTextOpacity->setPageStep(10);
    mTextOpacity->setFocusPolicy(Qt::NoFocus);
    mTextOpacity->setToolTip(tr("Background Opacity"));
    layout->addWidget(mTextOpacity, 3);
    connect(mTextOpacity, &QSlider::valueChanged, this, [this](int val) {
        mTextOverlay->setBackgroundOpacity(val / 100.0);
    });

    QToolButton *apply = addBarButton(layout, "check", tr("Apply"));
    apply->setIcon(barIcon("check", QColor(0, 204, 255)));
    connect(apply, &QToolButton::clicked, this, [this] {
        finishText(true);
    });
}

void DkMobileUi::startText()
{
    if (mTextActive || mDrawActive || mCropActive || mViewport->getImage().isNull())
        return;

    closeTool(true);

    mTextOverlay->setGeometry(mViewport->rect());
    mTextOverlay->reset();
    mTextOverlay->show();
    mTextOverlay->raise();
    mTextEdit->clear();
    mTextOverlay->setBackgroundOpacity(mTextOpacity->value() / 100.0); // keeps the last choice
    mTextActive = true;
    updateChrome();
    showTextInput();
}

void DkMobileUi::showTextInput()
{
    if (!mTextActive)
        return;

    mTextDialog->setFixedSize(mWindow->size());
    mTextDialog->show();
    mTextDialog->raise();
    mTextDialog->activateWindow();
    mTextEdit->setFocus();
}

void DkMobileUi::finishText(bool apply)
{
    if (!mTextActive)
        return;

    QSharedPointer<DkImageContainerT> imgC = mCentral->getCurrentImage();
    const QString text = mTextOverlay->text().trimmed();

    if (apply && !text.isEmpty() && imgC) {
        QImage img = mViewport->getImage();

        if (img.format() != QImage::Format_RGB32 && img.format() != QImage::Format_ARGB32
            && img.format() != QImage::Format_ARGB32_Premultiplied)
            img = img.convertToFormat(img.hasAlphaChannel() ? QImage::Format_ARGB32 : QImage::Format_RGB32);

        // screen -> image: the view cannot change while the overlay is shown
        const QPointF o = mViewport->mapToImagePixel(QPointF(0, 0));
        const QPointF x = mViewport->mapToImagePixel(QPointF(100, 0));
        const qreal scale = QLineF(o, x).length() / 100.0;

        QPainter p(&img);
        p.translate(mViewport->mapToImagePixel(mTextOverlay->center()));
        p.rotate(mTextOverlay->rotation());
        p.scale(mTextOverlay->scale() * scale, mTextOverlay->scale() * scale);
        DkMobileTextOverlay::paintLabel(p, text, mTextOverlay->backgroundOpacity());
        p.end();

        imgC->setImage(img, tr("Text"));
        mViewport->setEditedImage(imgC);
    }

    mTextOverlay->hide();
    mTextDialog->hide();
    mTextEdit->clear();
    mTextActive = false;
    updateChrome();
}

void DkMobileUi::createMenu()
{
    DkActionManager &am = DkActionManager::instance();

    mMenu = new QMenu(mCentral);
    mMenu->setStyleSheet(menuStyleSheet);

    // no gallery entry: pinching the image small leads there, a tap on a photo back;
    // no open entries either: the gallery browses the folders

    // pinching the image small shows the gallery
    connect(mViewport, &DkBaseViewPort::pinchedSmall, this, [this] {
        if (mTool != tool_none || mCropActive) {
            mViewport->fullView();
            return;
        }
        mViewport->fullView();
        mCentral->showThumbView(true);
    });

    auto addAction = [this](QAction *action, const QString &text) {
        // a second action with our own text: the desktop ones carry shortcuts and mnemonics
        QAction *a = mMenu->addAction(text);
        connect(a, &QAction::triggered, action, [action] {
            action->trigger();
        });
        connect(mMenu, &QMenu::aboutToShow, a, [a, action] {
            a->setEnabled(action->isEnabled());
        });
        return a;
    };

    mRenameAction = mMenu->addAction(tr("Rename"));
    connect(mRenameAction, &QAction::triggered, am.action(DkActionManager::file_rename), &QAction::trigger);
    mMenu->addSeparator();
    addAction(am.action(DkActionManager::edit_undo), tr("Undo"));
    addAction(am.action(DkActionManager::edit_redo), tr("Redo"));
    mMenu->addSeparator();
    mDrawAction = mMenu->addAction(tr("Draw"));
    connect(mDrawAction, &QAction::triggered, this, &DkMobileUi::startDraw);
    mTextAction = mMenu->addAction(tr("Text"));
    connect(mTextAction, &QAction::triggered, this, &DkMobileUi::startText);
    mEraseAction = mMenu->addAction(tr("Erase"));
    mEraseAction->setVisible(DkMobileEraser::isAvailable());
    connect(mEraseAction, &QAction::triggered, this, &DkMobileUi::startErase);
    mMenu->addSeparator();
    addAction(am.action(DkActionManager::panel_exif), tr("Image Info"));
    // our own entry: the desktop action is disabled in the gallery, fullscreen has to work there too
    QAction *fullscreen = mMenu->addAction(tr("Fullscreen"));
    connect(fullscreen, &QAction::triggered, mWindow, &DkNoMacs::toggleFullScreen);
    connect(mMenu, &QMenu::aboutToShow, fullscreen, [this, fullscreen] {
        fullscreen->setText(mWindow->isFullScreen() ? tr("Exit Fullscreen") : tr("Fullscreen"));
    });
    addAction(am.action(DkActionManager::edit_preferences), tr("Settings"));
    mMenu->addSeparator();
    addAction(am.action(DkActionManager::file_exit), tr("Quit"));

    connect(mMenu, &QMenu::aboutToShow, this, [this] {
        const bool gallery = mTabMode == DkTabInfo::tab_thumb_preview;
        mRenameAction->setEnabled(!gallery && mCentral->getCurrentImage());
        mDrawAction->setEnabled(!gallery && DkActionManager::instance().action(DkActionManager::edit_crop)->isEnabled());
        mTextAction->setEnabled(mDrawAction->isEnabled());
        mEraseAction->setEnabled(mDrawAction->isEnabled());
    });

    mMenuButton = new DkMobileMenuButton(mCentral);
    connect(mMenuButton, &QAbstractButton::clicked, this, [this] {
        mMenu->popup(mMenuButton->mapToGlobal(QPoint(4, mMenuButton->height() - 4)));
    });
}

bool DkMobileUi::eventFilter(QObject *obj, QEvent *event)
{
    if (obj == mTextDialog) {
        // a touch beside the text field: done typing. The window is closed while it still has the keyboard
        // focus, see createTextBar()
        if (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::TouchBegin) {
            mTextDialog->hide();
            return true;
        }
        return QObject::eventFilter(obj, event);
    }

    if (obj == mWindow) {
        if (event->type() == QEvent::WindowStateChange) {
            mBarsHidden = false; // entering and leaving fullscreen start with the bars
            QMetaObject::invokeMethod(this, &DkMobileUi::updateChrome, Qt::QueuedConnection);
        }
        return QObject::eventFilter(obj, event);
    }

    if (obj == mCentral && (event->type() == QEvent::Resize || event->type() == QEvent::Show)) {
        relayout();
    } else if (obj != mCentral && (event->type() == QEvent::Show || event->type() == QEvent::Hide)) {
        const bool crop = event->type() == QEvent::Show;
        if (crop != mCropActive) {
            mCropActive = crop;
            if (crop) {
                closeTool(true);
                setCropRatio(0);
            }
            updateChrome();
        }
    }

    return QObject::eventFilter(obj, event);
}

void DkMobileUi::relayout()
{
    const QRect r = mCentral->rect();

    // keep off the lower screen edge (compositor gestures), less so in landscape
    const int gap = r.height() > 520 ? barBottomGap : 6;
    const QRect bar(0, r.height() - barHeight - gap, r.width(), barHeight);

    mBar->setGeometry(bar);
    mCropBar->setGeometry(bar);
    mDrawBar->setGeometry(bar);
    mDrawOverlay->setGeometry(mViewport->rect());
    mTextBar->setGeometry(bar);
    mTextOverlay->setGeometry(mViewport->rect());

    const int ph = mPanel->sizeHint().height();
    mPanel->setGeometry(0, bar.top() - ph, r.width(), ph);
    const int eh = mErasePanel->sizeHint().height();
    mErasePanel->setGeometry(0, bar.top() - eh, r.width(), eh);

    mMenuButton->setGeometry(6, 6, cornerButton, cornerButton);
    mCloseButton->setGeometry(r.width() - cornerButton - 8, 8, cornerButton, cornerButton);

    for (QWidget *w : {static_cast<QWidget *>(mBar),
                       static_cast<QWidget *>(mCropBar),
                       static_cast<QWidget *>(mDrawBar),
                       static_cast<QWidget *>(mTextBar),
                       static_cast<QWidget *>(mPanel),
                       static_cast<QWidget *>(mErasePanel),
                       static_cast<QWidget *>(mMenuButton),
                       static_cast<QWidget *>(mCloseButton)})
        w->raise();
}

void DkMobileUi::updateChrome()
{
    const bool imageView = mTabMode == -1 || mTabMode == DkTabInfo::tab_single_image
        || mTabMode == DkTabInfo::tab_empty;
    const bool gallery = mTabMode == DkTabInfo::tab_thumb_preview;
    const bool crop = imageView && mCropActive;
    const bool text = imageView && mTextActive && !crop;
    const bool draw = (imageView && mDrawActive && !crop) || text; // both replace the bar

    if (mTextActive && !text) {
        mTextActive = false;
        mTextOverlay->hide();
        mTextDialog->hide();
    }

    // leaving the image ends drawing
    if (mDrawActive && (!draw || text)) {
        cancelErase();
        mDrawActive = false;
        mEraseMode = false;
        mDrawOverlay->hide();
        mDrawOverlay->setLocked(false);
        mDrawOverlay->clear();
    }

    if (!imageView)
        mBarsHidden = false;

    mBar->setVisible(imageView && !crop && !draw && !mBarsHidden);
    mCropBar->setVisible(crop);
    mDrawBar->setVisible(draw && !text);
    mErasePanel->setVisible(draw && !text && mEraseRunning);
    mDrawUndoButton->setEnabled(!mEraseRunning && !mDrawOverlay->isEmpty());
    mDrawApplyButton->setEnabled(!mEraseRunning);
    mTextBar->setVisible(text);
    mPanel->setVisible(imageView && !crop && !draw && mTool != tool_none);
    // a tap on the image hides the bar and the menu button, the next one brings them back
    mMenuButton->setVisible((imageView && !crop && !draw && !mBarsHidden) || gallery);
    mCloseButton->setVisible(!imageView && !gallery);

    relayout();
}

void DkMobileUi::updateEnabled()
{
    // the adjustments need an image, like cropping does
    const bool enable = DkActionManager::instance().action(DkActionManager::edit_crop)->isEnabled();

    for (auto *b : std::as_const(mToolButtons))
        b->setEnabled(enable);
    mSaveButton->setEnabled(enable);
}

QString DkMobileUi::toolName(int tool) const
{
    switch (tool) {
    case tool_adjust:
        return tr("Color");
    case tool_exposure:
        return tr("Exposure");
    case tool_sharpen:
        return tr("Sharpen");
    case tool_blur:
        return tr("Blur");
    default:
        return {};
    }
}

static QSharedPointer<DkBaseManipulatorExt> toolManipulator(int tool)
{
    static const DkManipulatorManager::ExtendedManipulator ids[] = {
        DkManipulatorManager::mpl_hue,
        DkManipulatorManager::mpl_exposure,
        DkManipulatorManager::mpl_unsharp_mask,
        DkManipulatorManager::mpl_blur,
    };

    if (tool < 0 || tool >= static_cast<int>(sizeof(ids) / sizeof(ids[0])))
        return {};

    return DkActionManager::instance().manipulatorManager().manipulatorExt(ids[tool]);
}

QString DkMobileUi::lastEditName() const
{
    auto imgC = mViewport->imageContainer();
    if (!imgC)
        return {};

    auto l = imgC->getLoader();
    if (l->history()->isEmpty() || l->historyIndex() <= 0)
        return {};

    return l->lastEdit().editName();
}

// puts the manipulator of a tool in its neutral state without touching the image
void DkMobileUi::resetTool(int tool)
{
    auto mpl = toolManipulator(tool);
    if (!mpl)
        return;

    QSignalBlocker blocker(mpl->action());

    if (auto hue = qSharedPointerDynamicCast<DkHueManipulator>(mpl)) {
        hue->setHue(0);
        hue->setSaturation(0);
        hue->setValue(0);
    } else if (auto exp = qSharedPointerDynamicCast<DkExposureManipulator>(mpl)) {
        exp->setExposure(0.0);
        exp->setOffset(0.0);
        exp->setGamma(1.0);
    } else if (auto usm = qSharedPointerDynamicCast<DkUnsharpMaskManipulator>(mpl)) {
        usm->setSigma(2);
        usm->setAmount(0);
    } else if (auto blur = qSharedPointerDynamicCast<DkBlurManipulator>(mpl)) {
        blur->setSigma(0);
    }
}

void DkMobileUi::toggleTool(int tool)
{
    if (mTool == tool)
        closeTool(true);
    else
        openTool(tool);
}

void DkMobileUi::openTool(int tool)
{
    if (mTool != tool_none)
        closeTool(true);

    auto mpl = toolManipulator(tool);
    auto imgC = mViewport->imageContainer();
    if (!mpl || !imgC || !imgC->hasImage()) {
        updateChrome();
        return;
    }

    // nomacs merges an edit into the previous one if both come from the same manipulator.
    // So if this tool made the last edit we continue it with its values, otherwise we start neutral.
    if (lastEditName() != mpl->name())
        resetTool(tool);

    mTool = tool;
    mToolFile = imgC->filePath();
    mBarsHidden = false;

    mPanel->clearSliders();
    mPanel->setTitle(toolName(tool));

    if (auto hue = qSharedPointerDynamicCast<DkHueManipulator>(mpl)) {
        auto *b = mPanel->addSlider(tr("Brightness"), -100, 100, hue->value());
        connect(b, &DkMobileSlider::valueChanged, this, [hue](int val) {
            hue->setValue(val);
        });
        auto *s = mPanel->addSlider(tr("Saturation"), -100, 100, hue->saturation());
        connect(s, &DkMobileSlider::valueChanged, this, [hue](int val) {
            hue->setSaturation(val);
        });
        auto *h = mPanel->addSlider(tr("Hue"), -180, 180, hue->hue());
        connect(h, &DkMobileSlider::valueChanged, this, [hue](int val) {
            hue->setHue(val);
        });
    } else if (auto exp = qSharedPointerDynamicCast<DkExposureManipulator>(mpl)) {
        // same curve as the desktop slider: fine around zero, +-3 at the ends squared
        const double e = exp->exposure();
        const double ev = (e < 0 ? -1.0 : 1.0) * std::sqrt(std::abs(e));
        auto *es = mPanel->addSlider(tr("Exposure"), -100, 100, qRound(ev / 0.03));
        connect(es, &DkMobileSlider::valueChanged, this, [exp](int val) {
            const double v = val * 0.03;
            exp->setExposure(v * std::abs(v));
        });

        auto *os = mPanel->addSlider(tr("Offset"), -100, 100, qRound(exp->offset() / 0.005));
        connect(os, &DkMobileSlider::valueChanged, this, [exp](int val) {
            exp->setOffset(val * 0.005);
        });

        // gamma 0.25 .. 4, logarithmic so the middle of the slider is 1
        const double g = qMax(exp->gamma(), 0.01);
        auto *gs = mPanel->addSlider(tr("Gamma"), -100, 100, qBound(-100, qRound(std::log2(g) * 50.0), 100));
        gs->setValueText([](int val) {
            return QString::number(std::pow(2.0, val / 50.0), 'f', 2);
        });
        connect(gs, &DkMobileSlider::valueChanged, this, [exp](int val) {
            exp->setGamma(std::pow(2.0, val / 50.0));
        });
    } else if (auto usm = qSharedPointerDynamicCast<DkUnsharpMaskManipulator>(mpl)) {
        auto *as = mPanel->addSlider(tr("Amount"), 0, 200, usm->amount());
        as->setValueText([](int val) {
            return QString::number(val) + " %";
        });
        connect(as, &DkMobileSlider::valueChanged, this, [usm](int val) {
            usm->setAmount(val);
        });
        auto *rs = mPanel->addSlider(tr("Radius"), 1, 30, qBound(1, usm->sigma(), 30));
        rs->setValueText([](int val) {
            return QString::number(val) + " px";
        });
        connect(rs, &DkMobileSlider::valueChanged, this, [usm](int val) {
            usm->setSigma(val);
        });
    } else if (auto blur = qSharedPointerDynamicCast<DkBlurManipulator>(mpl)) {
        auto *bs = mPanel->addSlider(tr("Radius"), 0, 50, qBound(0, blur->sigma(), 50));
        bs->setValueText([](int val) {
            return QString::number(val) + " px";
        });
        connect(bs, &DkMobileSlider::valueChanged, this, [this, blur](int val) {
            if (val > 0) {
                blur->setSigma(val);
            } else {
                // no blur is no edit at all
                {
                    QSignalBlocker blocker(blur->action());
                    blur->setSigma(0);
                }
                mViewport->discardManipulator(blur->name());
            }
        });
    }

    for (int idx = 0; idx < mToolButtons.size(); idx++)
        mToolButtons[idx]->setChecked(idx == tool);

    mPanel->adjustSize();
    updateChrome();
}

void DkMobileUi::closeTool(bool keepEdit)
{
    if (mTool == tool_none)
        return;

    const int tool = mTool;
    mTool = tool_none;

    if (!keepEdit) {
        if (auto mpl = toolManipulator(tool)) {
            mViewport->discardManipulator(mpl->name());
            resetTool(tool);
        }
    }

    for (auto *b : std::as_const(mToolButtons))
        b->setChecked(false);

    updateChrome();
}

void DkMobileUi::showSaveMenu()
{
    closeTool(true);

    auto *menu = new QMenu(mSaveButton);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->setStyleSheet(menuStyleSheet);

    QAction *overwrite = menu->addAction(tr("Overwrite Original"));
    connect(overwrite, &QAction::triggered, mViewport, [this] {
        mViewport->saveFileDirect(false);
    });
    overwrite->setEnabled(mViewport->isEdited());

    QAction *copy = menu->addAction(tr("Save as Copy"));
    connect(copy, &QAction::triggered, mViewport, [this] {
        mViewport->saveFileDirect(true);
    });

    // above the button, right aligned
    const QSize s = menu->sizeHint();
    const QPoint pos = mSaveButton->mapToGlobal(QPoint(mSaveButton->width() - s.width() - 4, -s.height() - 4));
    menu->popup(pos);
}

void DkMobileUi::nextCropRatio()
{
    setCropRatio((mCropRatio + 1) % numCropRatios);
}

void DkMobileUi::setCropRatio(int idx)
{
    mCropRatio = qBound(0, idx, numCropRatios - 1);
    const CropRatio &r = cropRatios[mCropRatio];

    mRatioButton->setText(mCropRatio == 0 ? tr("Free") : QString::fromLatin1(r.name));
    mViewport->getController()->getCropWidget()->lockAspectRatio(r.w, r.h);
}

}
