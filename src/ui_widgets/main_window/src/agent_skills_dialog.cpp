#include "agent_skills_dialog.h"

#include <QApplication>
#include <QColor>
#include <QDesktopServices>
#include <QFile>
#include <QFont>
#include <QScrollBar>
#include <QTextBrowser>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QUrl>
#include <QVBoxLayout>

namespace {

constexpr auto kSkillsResource = ":/documents/LTM-Agent.skills";
constexpr auto kArchitectureResource = ":/documents/ARCHITECTURE.md";
constexpr auto kBackUrl = "ltm-skills://back";

QString readMarkdown(const QString &resourcePath)
{
    QFile file(resourcePath);
    if (!file.open(QIODevice::ReadOnly))
        return QStringLiteral("无法读取文档：%1").arg(resourcePath);

    QString text = QString::fromUtf8(file.readAll());
    if (text.startsWith(QStringLiteral("---"))) {
        const qsizetype end = text.indexOf(QStringLiteral("\n---"), 3);
        if (end >= 0)
            text.remove(0, end + 4);
    }
    return text;
}

} // namespace

class AgentSkillsDialog::Private
{
public:
    explicit Private(AgentSkillsDialog *owner) : owner(owner) {}

    void setup();
    void showDocument(const QString &resourcePath);
    void highlightEntryCallouts();

    AgentSkillsDialog *owner = nullptr;
    QTextBrowser *browser = nullptr;
};

void AgentSkillsDialog::Private::setup()
{
    owner->setWindowTitle(QStringLiteral("Agent Skills - LTM-Monitor"));
    owner->setWindowIcon(QApplication::windowIcon());
    owner->setWindowModality(Qt::NonModal);
    owner->setMinimumSize(720, 520);
    owner->resize(980, 760);

    auto *layout = new QVBoxLayout(owner);
    layout->setContentsMargins(10, 10, 10, 10);

    browser = new QTextBrowser(owner);
    browser->setObjectName(QStringLiteral("agentSkillsBrowser"));
    browser->setOpenLinks(false);
    browser->setOpenExternalLinks(false);
    browser->setFrameShape(QFrame::NoFrame);
    browser->setStyleSheet(QStringLiteral(
        "QTextBrowser { background: #ffffff; color: #202124;"
        " border: 1px solid #d7d9dd; padding: 10px; }"));
    browser->document()->setDefaultFont(
        QFont(QStringLiteral("Microsoft YaHei UI"), 11));
    layout->addWidget(browser);

    QObject::connect(browser, &QTextBrowser::anchorClicked,
                     owner, [this](const QUrl &url) {
        if (url.toString() == QLatin1String(kBackUrl)) {
            showDocument(QString::fromLatin1(kSkillsResource));
            return;
        }
        if (url.fileName().compare(QStringLiteral("ARCHITECTURE.md"),
                                   Qt::CaseInsensitive) == 0) {
            showDocument(QString::fromLatin1(kArchitectureResource));
            return;
        }
        if (url.scheme() == QStringLiteral("http")
            || url.scheme() == QStringLiteral("https")) {
            QDesktopServices::openUrl(url);
        }
    });

    showDocument(QString::fromLatin1(kSkillsResource));
}

void AgentSkillsDialog::Private::showDocument(const QString &resourcePath)
{
    QString text = readMarkdown(resourcePath);
    if (resourcePath == QLatin1String(kArchitectureResource)) {
        text.prepend(QStringLiteral(
            "[返回 LTM-Agent.skills](ltm-skills://back)\n\n---\n\n"));
    }

    browser->setMarkdown(text);
    highlightEntryCallouts();
    browser->verticalScrollBar()->setValue(0);
}

void AgentSkillsDialog::Private::highlightEntryCallouts()
{
    const auto highlightText = [this](const QString &text) {
        QTextCursor cursor = browser->document()->find(text);
        if (cursor.isNull())
            return;

        QTextCharFormat charFormat;
        charFormat.setBackground(QColor(QStringLiteral("#fff3cd")));
        charFormat.setFontWeight(QFont::Bold);
        cursor.mergeCharFormat(charFormat);
    };

    highlightText(
        QStringLiteral("用户可以直接复制本文档，把它交给 Agent 即可。"));
    highlightText(
        QStringLiteral("Codex、Claude、DeepSeek Harness、Workbuddy、Kimi"));
}

AgentSkillsDialog::AgentSkillsDialog(QWidget *parent)
    : QDialog(parent)
    , pimpl(new Private(this))
{
    pimpl->setup();
}

AgentSkillsDialog::~AgentSkillsDialog()
{
    delete pimpl;
}
