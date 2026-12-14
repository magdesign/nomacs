/*******************************************************************************************************
 DkMobile.h

 nomacs is a fast and small image viewer with the capability of synchronizing multiple instances

 Touch UI for phones (portrait screens, no keyboard): a bottom bar with the
 most common edit functions, a menu button and slider panels for adjustments.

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

#include <QAbstractButton>
#include <QColor>
#include <QElapsedTimer>
#include <QFrame>
#include <QObject>
#include <QPolygonF>
#include <QVector>

#include <functional>

class QAction;
class QBoxLayout;
class QDialog;
class QKeyEvent;
class QLabel;
class QLineEdit;
class QPainter;
class QProgressBar;
class QTimer;
class QWheelEvent;
class QMenu;
class QSlider;
class QToolButton;

namespace nmc
{
class DkNoMacs;
class DkCentralWidget;
class DkViewPort;

// the menu button in the top left corner (a triangle, visible on bright and dark images)
class DkMobileMenuButton : public QAbstractButton
{
    Q_OBJECT

public:
    explicit DkMobileMenuButton(QWidget *parent = nullptr);

protected:
    void paintEvent(QPaintEvent *event) override;
};

// one parameter of an adjustment: title, value and a slider big enough for a finger
class DkMobileSlider : public QWidget
{
    Q_OBJECT

public:
    DkMobileSlider(const QString &title, int min, int max, int value, QWidget *parent = nullptr);

    void setValueText(const std::function<QString(int)> &text);
    int value() const;

signals:
    void valueChanged(int value);

private:
    void updateText();

    QLabel *mValueLabel = nullptr;
    QSlider *mSlider = nullptr;
    std::function<QString(int)> mText;
};

// the sliders of one adjustment, shown above the bar
class DkMobileEditPanel : public QFrame
{
    Q_OBJECT

public:
    explicit DkMobileEditPanel(QWidget *parent = nullptr);

    void setTitle(const QString &title);
    void clearSliders();
    DkMobileSlider *addSlider(const QString &title, int min, int max, int value);

signals:
    void accepted();
    void rejected();

private:
    QLabel *mTitle = nullptr;
    QBoxLayout *mSliderLayout = nullptr;
    QVector<DkMobileSlider *> mSliders;
};

// free hand drawing with a finger: lies on top of the viewport and collects the strokes
class DkMobileDrawOverlay : public QWidget
{
    Q_OBJECT

public:
    explicit DkMobileDrawOverlay(QWidget *parent = nullptr);

    void clear();
    void undoStroke();
    bool isEmpty() const;
    const QVector<QPolygonF> &strokes() const; // in widget coordinates

    static QColor color();
    static qreal penWidth(); // on the screen

    // another pen than the one of the Draw tool
    void setBrush(const QColor &color, qreal width);
    qreal brushWidth() const;

    // a locked overlay shows its strokes but takes no new ones
    void setLocked(bool locked);

signals:
    void strokesChanged();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    bool event(QEvent *event) override;

private:
    QVector<QPolygonF> mStrokes;
    bool mDrawing = false;
    bool mLocked = false;
    QColor mColor;
    qreal mPenWidth = 0.0;
};

// a text label on top of the viewport: one finger moves it, two fingers scale and rotate it
class DkMobileTextOverlay : public QWidget
{
    Q_OBJECT

public:
    explicit DkMobileTextOverlay(QWidget *parent = nullptr);

    void reset();
    void setText(const QString &text);
    void setBackgroundOpacity(qreal opacity); // of the black box, 0-1
    qreal backgroundOpacity() const;
    QString text() const;
    QPointF center() const; // in widget coordinates
    qreal scale() const;
    qreal rotation() const; // degrees

    // white text on a black box, centered at the origin of the painter
    static void paintLabel(QPainter &p, const QString &text, qreal backgroundOpacity = 1.0);

signals:
    void keyTyped(QKeyEvent *event); // a key arrived here instead of the text field
    void placingStarted(); // a finger went down on the label layer

protected:
    bool event(QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    void scaleBy(qreal factor);

    QString mText;
    QPointF mCenter;
    qreal mScale = 1.0;
    qreal mRotation = 0.0;
    qreal mBgOpacity = 1.0;

    // last touch state
    int mTouchPoints = 0;
    QPointF mLastPos; // one finger or the middle of two
    qreal mLastDist = 0.0;
    qreal mLastAngle = 0.0;
    QPointF mLastMouse;
};

// creates the mobile widgets on top of the central widget and keeps them in place
class DllCoreExport DkMobileUi : public QObject
{
    Q_OBJECT

public:
    explicit DkMobileUi(DkNoMacs *window);

    // true if the screen looks like a phone (small, upright)
    static bool isPhoneScreen();

protected:
    bool eventFilter(QObject *obj, QEvent *event) override;

private:
    enum Tool {
        tool_none = -1,
        tool_adjust,
        tool_exposure,
        tool_sharpen,
        tool_blur,

        tool_end
    };

    void createBar();
    void createCropBar();
    void createDrawBar();
    void startDraw();
    void beginDraw();
    void finishDraw(bool apply);
    void endDraw();
    void startErase();
    void runErase();
    void eraseFinished(int job, const QImage &result, const QString &error);
    void cancelErase();
    void createTextBar();
    void startText();
    void finishText(bool apply);
    void showTextInput();
    void createMenu();
    QToolButton *addBarButton(QBoxLayout *layout, const QString &icon, const QString &tip, bool group = false);
    QToolButton *addActionButton(QBoxLayout *layout, const QString &icon, QAction *action);

    void relayout();
    void updateChrome();
    void updateEnabled();

    void toggleTool(int tool);
    void openTool(int tool);
    void closeTool(bool keepEdit);
    QString toolName(int tool) const;
    void resetTool(int tool);
    QString lastEditName() const;

    void showSaveMenu();
    void nextCropRatio();
    void setCropRatio(int idx);

    DkNoMacs *mWindow = nullptr;
    DkCentralWidget *mCentral = nullptr;
    DkViewPort *mViewport = nullptr;

    DkMobileMenuButton *mMenuButton = nullptr;
    QToolButton *mCloseButton = nullptr;
    QMenu *mMenu = nullptr;
    QAction *mRenameAction = nullptr;

    QFrame *mBar = nullptr;
    QFrame *mCropBar = nullptr;
    QFrame *mDrawBar = nullptr;
    DkMobileDrawOverlay *mDrawOverlay = nullptr;
    QToolButton *mDrawUndoButton = nullptr;
    QToolButton *mDrawApplyButton = nullptr;
    QAction *mDrawAction = nullptr;
    bool mDrawActive = false;

    // the eraser paints with the draw overlay, then a model fills the painted area
    QAction *mEraseAction = nullptr;
    QFrame *mErasePanel = nullptr;
    QLabel *mEraseLabel = nullptr;
    QProgressBar *mEraseProgress = nullptr;
    QTimer *mEraseTimer = nullptr; // moves the progress bar
    QTimer *mEraseRelease = nullptr; // frees the model some time after its last use
    QElapsedTimer mEraseClock; // since the erase was started
    QElapsedTimer mEraseLoadClock; // since the model started to load
    qreal mEraseSeconds = 15.0; // expected duration of the model run, from the last one
    qreal mEraseLoadSeconds = 24.0; // expected duration of loading the model, from the last time
    qreal mEraseExpected = 15.0; // of the running job, with the rest of the loading
    bool mEraseWaitedForModel = false;
    bool mEraseMode = false;
    bool mEraseRunning = false;
    int mEraseJob = 0;
    QFrame *mTextBar = nullptr;
    DkMobileTextOverlay *mTextOverlay = nullptr;
    QLineEdit *mTextEdit = nullptr;
    QDialog *mTextDialog = nullptr;
    QSlider *mTextOpacity = nullptr;
    QAction *mTextAction = nullptr;
    bool mTextActive = false;
    QToolButton *mRatioButton = nullptr;
    QToolButton *mSaveButton = nullptr;
    QVector<QToolButton *> mToolButtons;
    DkMobileEditPanel *mPanel = nullptr;

    int mTabMode = -1;
    int mTool = tool_none;
    int mCropRatio = 0;
    bool mBarsHidden = false;
    bool mCropActive = false;
    QString mToolFile; // the image the open tool works on
};

}
