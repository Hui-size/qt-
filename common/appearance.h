#pragma once

#include <QApplication>
#include <QLabel>

namespace Appearance {

inline void apply(QApplication &app)
{
    app.setStyle("Fusion");
    app.setFont(QFont("Microsoft YaHei UI", 10));
    app.setStyleSheet(QStringLiteral(R"(
        QWidget#window { background: #eef2f6; color: #192c3d; }
        QFrame#banner { background: #17344a; border-radius: 10px; }
        QLabel#title { color: white; font-size: 24px; font-weight: 700; }
        QLabel#badge { color: #ffd78f; font-weight: 600; }
        QLabel#section { color: #17344a; font-size: 15px; font-weight: 700; }
        QLabel#status { color: #39576b; }
        QLineEdit, QSpinBox, QComboBox, QListWidget, QPlainTextEdit {
            background: #ffffff; color: #192c3d;
            border: 1px solid #aabac7; border-radius: 5px;
            padding: 6px; selection-background-color: #cce8e6; selection-color: #152f40;
        }
        QLineEdit:focus, QSpinBox:focus, QComboBox:focus, QListWidget:focus, QPlainTextEdit:focus {
            border: 1px solid #007a72;
        }
        QLineEdit:disabled, QSpinBox:disabled, QComboBox:disabled { color: #587082; background: #e6edf3; }
        QPlainTextEdit, QListWidget { padding: 9px; }
        QListWidget::item { padding: 5px 3px; }
        QPushButton {
            background: #ffffff; color: #17344a; border: 1px solid #aabac7;
            border-radius: 5px; padding: 7px 14px; font-weight: 600;
        }
        QPushButton#primary { background: #006b63; color: white; border-color: #006b63; }
        QPushButton:hover { border-color: #006b63; }
        QPushButton#primary:hover { background: #00564f; }
        QPushButton:focus { border: 2px solid #007a72; padding: 6px 13px; }
        QPushButton#primary:focus { border-color: #e3a34d; }
        QPushButton:disabled, QPushButton#primary:disabled {
            background: #e1e8ee; color: #566875; border-color: #c9d4de;
        }
    )"));
}

inline QLabel *label(const QString &value, const char *role)
{
    auto *widget = new QLabel(value);
    widget->setObjectName(QString::fromLatin1(role));
    widget->setTextFormat(Qt::PlainText);
    return widget;
}

}
