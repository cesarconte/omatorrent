// File picker abstraction following Omacut (MIT, David Heinemeier Hansson).
#pragma once

#include <QObject>
#include <QUrl>

class FilePicker : public QObject {
    Q_OBJECT

public:
    explicit FilePicker(QObject *parent = nullptr) : QObject(parent) {}
    ~FilePicker() override = default;

    virtual void openPlugin() = 0;

signals:
    void pluginSelected(const QUrl &url);
    void failed(const QString &message);
};
