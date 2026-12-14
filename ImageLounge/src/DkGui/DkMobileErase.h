/*******************************************************************************************************
 DkMobileErase.h

 nomacs is a fast and small image viewer with the capability of synchronizing multiple instances

 Object eraser of the touch UI: fills a painted area of an image with the
 LaMa inpainting model, run by ONNX Runtime on the CPU.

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
#pragma once

#include "nmc_config.h"

#include <QImage>
#include <QRect>
#include <QString>
#include <QStringList>

namespace nmc
{

// Removes objects from photos. The model sees a square crop around the painted area that is much wider
// than the area itself (context), scaled to the 512 x 512 pixels the model was exported for.
class DllCoreExport DkMobileEraser
{
public:
    // false if nomacs was built without ONNX Runtime
    static bool isAvailable();

    // the model file, empty if it is not installed
    static QString modelPath();
    static QStringList modelSearchPaths();

    // Fills the non-zero pixels of mask (Format_Grayscale8, size of img). bounds is the bounding box of
    // these pixels. Blocks for seconds: call it from a worker thread. Returns a null image on failure
    // (the reason is in error) or if cancel() was called.
    static QImage erase(const QImage &img, const QImage &mask, const QRect &bounds, QString *error = nullptr);

    // loads the model, which takes seconds: called from a worker thread when the tool opens, so the
    // model is ready when the user has painted
    static void preload();
    static bool isLoaded();

    // stops a running erase() from another thread
    static void cancel();

    // frees the memory of the loaded model
    static void releaseModel();
};

}
