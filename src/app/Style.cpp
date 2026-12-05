#include "app/Style.h"
#include <utility>

namespace vsr {

QString applicationStyleSheet(bool dark)
{
    auto sheet = QStringLiteral(R"(
        QMainWindow, QWidget { background: #f3f3f3; color: #1b1b1b; }
        QWidget#processingSidebar { background: #ffffff; }
        QWidget#processingSidebar { border-right: 1px solid #d1d1d1; }
        QToolBar { background: #f9f9f9; border: 0; border-bottom: 1px solid #d1d1d1; spacing: 4px; padding: 5px 8px; }
        QToolButton, QPushButton, QComboBox, QSpinBox, QDoubleSpinBox, QLineEdit {
            min-height: 28px; border: 1px solid #c8c8c8; border-radius: 3px; background: #ffffff; padding: 0 8px;
        }
        QToolButton:hover, QPushButton:hover, QComboBox:hover { background: #f0f0f0; border-color: #a8a8a8; }
        QToolButton:pressed, QPushButton:pressed { background: #e5e5e5; }
        QToolButton:disabled, QPushButton:disabled { color: #929292; background: #eeeeee; }
        QToolButton:checked, QPushButton:checked { background: #e5f1fb; border-color: #5aa7df; }
        QTabBar#communityTabs::tab { background: #f3f3f3; padding: 7px 10px; border-bottom: 2px solid #d1d1d1; }
        QTabBar#communityTabs::tab:hover { background: #f0f0f0; }
        QTabBar#communityTabs::tab:selected { background: #e5f1fb; border-bottom-color: #0067c0; }
        QLineEdit:focus, QComboBox:focus, QSpinBox:focus, QDoubleSpinBox:focus { border-bottom: 2px solid #0067c0; }
        QListWidget, QTreeWidget, QPlainTextEdit, QScrollArea { background: #ffffff; border: 1px solid #d1d1d1; }
        QListWidget::item { min-height: 32px; padding: 1px 6px; }
        QListWidget::item:selected { color: #111111; background: #d9ebf7; border-left: 3px solid #0067c0; }
        QTreeWidget#encodingQueue QHeaderView::section { background: #eeeeee; color: #1b1b1b; border: 0; border-right: 1px solid #d1d1d1; border-bottom: 1px solid #d1d1d1; padding: 6px 8px; }
        QTreeWidget#encodingQueue::item:selected { color: #111111; background: #d9ebf7; }
        QSplitter::handle { background: #d1d1d1; }
        QSlider::groove:horizontal { height: 4px; background: #c6c6c6; border-radius: 2px; }
        QSlider::sub-page:horizontal { background: #0067c0; border-radius: 2px; }
        QSlider::handle:horizontal { width: 12px; margin: -5px 0; border-radius: 6px; background: #0067c0; }
        QCheckBox[vrrToggle="true"] { border: 1px solid #a8a8a8; border-radius: 3px; padding: 5px; background: #ffffff; }
        QCheckBox[vrrToggle="true"]:checked { border-color: #0067c0; background: #d9ebf7; }
        QCheckBox[vrrToggle="true"]:hover { border-color: #0067c0; background: #e5f1fb; }
        QCheckBox::indicator { width: 15px; height: 15px; border: 1px solid #727272; border-radius: 2px; background: #ffffff; }
        QCheckBox::indicator:checked { background: #0067c0; border-color: #0067c0; image: url(:/ui/check.svg); }
        QMenu::item:selected, QComboBox QAbstractItemView::item:selected, QComboBox QAbstractItemView::item:hover { background: #d9ebf7; color: #111111; }
        QStatusBar { background: #f9f9f9; border-top: 1px solid #d1d1d1; }
        QToolTip { color: #111111; background: #ffffff; border: 1px solid #8a8a8a; padding: 4px; }
        QWidget#rendererParameterPanel, QWidget#rendererParameterPanel QLabel,
        QScrollArea#rendererParameters, QWidget#parameterEditor, QWidget#parameterEditor QWidget {
            background: transparent;
        }
        QWidget#parameterEditor QComboBox:hover, QWidget#parameterEditor QPushButton:hover { background: #f0f0f0; }
        QWidget#parameterEditor QPushButton:pressed { background: #e5e5e5; }
        QWidget#parameterEditor QComboBox QAbstractItemView { background: #ffffff; }
        QTableWidget#filterRegions { border: 0; }
        QTableWidget#filterRegions::item:selected { background: rgba(0, 103, 192, 53); border-left: 2px solid #0067c0; }
    )");
    if (dark) {
        const std::pair<const char *, const char *> colors[] = {
            {"#f3f3f3", "#202124"}, {"#1b1b1b", "#e8eaed"},
            {"#f9f9f9", "#292b30"}, {"#d1d1d1", "#50535a"},
            {"#c8c8c8", "#555860"}, {"#ffffff", "#292b30"},
            {"#f0f0f0", "#35383e"}, {"#a8a8a8", "#737780"},
            {"#e5e5e5", "#40444c"}, {"#eeeeee", "#25272b"},
            {"#e5f1fb", "#304761"}, {"#111111", "#e8eaed"},
            {"#d9ebf7", "#304761"}, {"#727272", "#969ba5"}
        };
        for (const auto &color : colors) sheet.replace(color.first, color.second);
    }
    return sheet;
}

}
