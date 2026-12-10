#ifndef SELECTION_TEXT_PROVIDER_H
#define SELECTION_TEXT_PROVIDER_H

#include <QObject>

class QProcess;

class SelectionTextProvider : public QObject
{
    Q_OBJECT

public:
    explicit SelectionTextProvider(QObject* parent = nullptr);

    Q_INVOKABLE void requestSelectedText();
    Q_INVOKABLE void cancelRequest();

signals:
    void selectedTextReady(QString text);
    void selectedTextFailed(QString reason);

private:
    void requestWaylandSelectedText();
    void readPrimarySelection(const QString& unavailableReason, bool trim);
    void finishRequest(quint64 request, const QString& text, const QString& unavailableReason);

    QProcess* m_waylandSelectionProcess = nullptr;

    quint64 m_request = 0;
};

#endif // SELECTION_TEXT_PROVIDER_H
