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

#include <QBoxLayout>
#include <QEvent>
#include <QGuiApplication>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QSignalBlocker>
#include <QSlider>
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

const QColor iconColor(240, 240, 240);
const QColor iconColorGroup(190, 190, 190);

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
    background-color: rgba(30, 30, 30, 235);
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
#DkMobileEditPanel QSlider {
    background: transparent;
    min-height: 40px;
}
#DkMobileEditPanel QSlider::groove:horizontal {
    height: 4px;
    background: #6e6e6e;
    border-radius: 2px;
}
#DkMobileEditPanel QSlider::sub-page:horizontal {
    background: #00ccff;
    border-radius: 2px;
}
#DkMobileEditPanel QSlider[bipolar="true"]::sub-page:horizontal {
    background: #6e6e6e;
}
#DkMobileEditPanel QSlider::handle:horizontal {
    background: #f0f0f0;
    width: 26px;
    height: 26px;
    margin: -11px 0px;
    border-radius: 13px;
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
    const qreal s = qMin(width(), height());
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

void DkMobileUi::createMenu()
{
    DkActionManager &am = DkActionManager::instance();

    mMenu = new QMenu(mCentral);
    mMenu->setStyleSheet(menuStyleSheet);

    mGalleryAction = mMenu->addAction(tr("Gallery"));
    connect(mGalleryAction, &QAction::triggered, this, [this] {
        const bool gallery = mTabMode == DkTabInfo::tab_thumb_preview;
        // back to the image only works if there is one
        if (gallery && !mCentral->getCurrentImage())
            return;
        mCentral->showThumbView(!gallery);
    });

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

    addAction(am.action(DkActionManager::file_open), tr("Open Image…"));
    addAction(am.action(DkActionManager::file_open_dir), tr("Open Folder…"));
    mMenu->addSeparator();
    addAction(am.action(DkActionManager::edit_undo), tr("Undo"));
    addAction(am.action(DkActionManager::edit_redo), tr("Redo"));
    mMenu->addSeparator();
    addAction(am.action(DkActionManager::panel_exif), tr("Image Info"));
    addAction(am.action(DkActionManager::view_fullscreen), tr("Fullscreen"));
    addAction(am.action(DkActionManager::edit_preferences), tr("Settings"));
    mMenu->addSeparator();
    addAction(am.action(DkActionManager::file_exit), tr("Quit"));

    connect(mMenu, &QMenu::aboutToShow, this, [this] {
        const bool gallery = mTabMode == DkTabInfo::tab_thumb_preview;
        mGalleryAction->setText(gallery ? tr("Back to Image") : tr("Gallery"));
        mGalleryAction->setEnabled(!gallery || mCentral->getCurrentImage());
    });

    mMenuButton = new DkMobileMenuButton(mCentral);
    connect(mMenuButton, &QAbstractButton::clicked, this, [this] {
        mMenu->popup(mMenuButton->mapToGlobal(QPoint(4, mMenuButton->height() - 4)));
    });
}

bool DkMobileUi::eventFilter(QObject *obj, QEvent *event)
{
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

    const int ph = mPanel->sizeHint().height();
    mPanel->setGeometry(0, bar.top() - ph, r.width(), ph);

    mMenuButton->setGeometry(6, 6, cornerButton, cornerButton);
    mCloseButton->setGeometry(r.width() - cornerButton - 8, 8, cornerButton, cornerButton);

    for (QWidget *w : {static_cast<QWidget *>(mBar),
                       static_cast<QWidget *>(mCropBar),
                       static_cast<QWidget *>(mPanel),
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

    if (!imageView)
        mBarsHidden = false;

    mBar->setVisible(imageView && !crop && !mBarsHidden);
    mCropBar->setVisible(crop);
    mPanel->setVisible(imageView && !crop && mTool != tool_none);
    mMenuButton->setVisible((imageView && !crop && !mBarsHidden) || gallery);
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
    mViewport->getController()->getCropWidget()->setFixedDiagonal(DkVector(r.w, r.h));
}

}
