#include "jlink_plugin.h"

#include "jlink_manager.h"
#include "jlink_widget.h"

#include <QStringConverter>
#include <QWidget>

quint32 JLinkPlugin::apiVersion() const
{
    return LTM_PLUGIN_API_VERSION;
}

QString JLinkPlugin::pluginId() const
{
    return QStringLiteral("ltm.jlink");
}

QString JLinkPlugin::displayName() const
{
    return QStringLiteral("J-Link 调试");
}

QIcon JLinkPlugin::pluginIcon() const
{
    return QIcon(QStringLiteral(":/jlink/icons/jlink.svg"));
}

QWidget *JLinkPlugin::createWidget()
{
    if (m_widget)
        return m_widget;

    m_widget = new JLinkWidget;
    m_widget->setWindowIcon(pluginIcon());
    m_widget->setWindowFlags(Qt::Tool | Qt::Window);
    m_widget->setWindowModality(Qt::NonModal);
    m_widget->setProperty(LTM_PLUGIN_MINIMIZABLE_PROPERTY, true);

    m_manager = new JLinkManager(m_widget);
    m_widget->connectManager(m_manager);
    connect(m_widget, &JLinkWidget::logMessage,
            this, [this](const QString &text, bool always) {
        if (m_context.publishConsoleText
            && (always || m_widget->consoleIoEnabled())) {
            m_context.publishConsoleText(text);
        }
    });
    connect(m_manager, &JLinkManager::rttTextReceived,
            this, [this](const QByteArray &data) {
        if (!m_widget || !m_widget->consoleIoEnabled()
            || !m_context.publishConsoleText) {
            return;
        }
        if (!m_textDecoder)
            m_textDecoder = std::make_unique<QStringDecoder>(
                QStringConverter::Utf8);
        m_context.publishConsoleText(m_textDecoder->decode(data));
    });
    connect(m_manager, &JLinkManager::rttSamplesReady,
            this, [this](const JLinkRttSampleBatch &batch) {
        if (m_context.publishChannelSamples) {
            m_context.publishChannelSamples(
                batch.sourceId, batch.firstChannel, batch.channelCount,
                batch.times, batch.values);
        }
    });
    connect(m_manager, &JLinkManager::rttStarted,
            this, [this](bool success, const QString &) {
        m_textDecoder.reset();
        if (success)
            m_textDecoder = std::make_unique<QStringDecoder>(
                QStringConverter::Utf8);
    });
    connect(m_widget, &JLinkWidget::consoleIoChanged,
            this, [this](bool enabled) {
        const QString source = QStringLiteral("ltm.jlink.rtt");
        if (!enabled) {
            if (m_context.clearConsoleInputHandler)
                m_context.clearConsoleInputHandler(source);
            return;
        }
        m_textDecoder = std::make_unique<QStringDecoder>(
            QStringConverter::Utf8);
        if (m_context.setConsoleInputHandler) {
            QPointer<JLinkManager> manager = m_manager;
            m_context.setConsoleInputHandler(
                source, [manager](const QByteArray &data) {
                    return manager && manager->writeRtt(0, data);
                });
        }
    });
    m_manager->start();
    return m_widget;
}

void JLinkPlugin::releasePlugin()
{
    if (!m_widget)
        return;
    if (m_context.clearConsoleInputHandler)
        m_context.clearConsoleInputHandler(QStringLiteral("ltm.jlink.rtt"));
    delete m_widget;
    m_widget = nullptr;
    m_manager = nullptr;
    m_textDecoder.reset();
}

void JLinkPlugin::setHostContext(const LtmPluginHostContext &context)
{
    m_context = context;
}
