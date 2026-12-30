#include "mainwindow.h"
#include "widgets/components.h"
#include "theme.h"
using namespace UiParts;

namespace {
// QTextDocument 的表格不支持 CSS 圆角。表格负责排版，在文字下方绘制消息背景。
class ChatBrowser final : public QTextBrowser {
public:
    using QTextBrowser::QTextBrowser;
protected:
    void paintEvent(QPaintEvent *event) override {
        QPainter painter(viewport());
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        for (auto *frame : document()->rootFrame()->childFrames()) {
            auto *table = qobject_cast<QTextTable *>(frame);
            if (!table || table->rows()!=2 || table->columns()!=2) continue;
            const auto right = table->cellAt(1,1);
            const bool user = right.firstPosition()!=right.lastPosition();
            const auto cell = user ? right : table->cellAt(1,0);
            const auto first = cursorRect(cell.firstCursorPosition());
            const auto last = cursorRect(cell.lastCursorPosition());
            const int left = qRound(document()->documentMargin()) + 12 - horizontalScrollBar()->value();
            const int split = cursorRect(right.firstCursorPosition()).left();
            const int x = (user ? split : left)-12;
            const int end = user ? qRound(document()->size().width()-document()->documentMargin()) - horizontalScrollBar()->value() : split-12;
            QRectF bubble(x, first.top()-10, end-x, last.bottom()-first.top()+21);
            if (!bubble.intersects(event->rect())) continue;
            painter.setBrush(QColor(user ? "#704ACF" : "#222630"));
            painter.drawRoundedRect(bubble, 13, 13);
        }
        painter.end();
        QTextBrowser::paintEvent(event);
    }
};

// QTextDocument 负责 CommonMark/GitHub 风格 Markdown；只取 body 内容嵌入现有聊天气泡。
// 用户输入、加载中和错误消息不走这里，仍按纯文本转义，避免把提示语误当成 Markdown。
QString markdownFragment(const QString &markdown) {
    QTextDocument document;
    document.setMarkdown(markdown);
    const QString html = document.toHtml();
    const int bodyTag = html.indexOf(QStringLiteral("<body"), 0, Qt::CaseInsensitive);
    const int start = bodyTag >= 0 ? html.indexOf(QLatin1Char('>'), bodyTag) + 1 : -1;
    const int end = html.lastIndexOf(QStringLiteral("</body>"), -1, Qt::CaseInsensitive);
    if (start > 0 && end > start) return html.mid(start, end - start).trimmed();
    QString fallback = markdown.toHtmlEscaped();
    fallback.replace(QLatin1Char('\n'), QStringLiteral("<br>"));
    return fallback;
}

}

QWidget *MainWindow::createAiPage() {
    auto *page = new QWidget(this);
    auto *layout = pageLayout(page);
    auto *top = new QHBoxLayout;
    top->addWidget(pageHeader(QStringLiteral("AI 经营助手"), QStringLiteral("基于营业报表进行分析，不会直接访问数据库"), page), 1);
    m_aiStatusLabel = new QLabel(QStringLiteral("AI 连接状态未知"), page);
    m_aiStatusLabel->setObjectName(QStringLiteral("hintLabel"));
    top->addWidget(m_aiStatusLabel);
    layout->addLayout(top);

    auto *settingsCard = new QDialog(page);
    settingsCard->setWindowTitle("DeepSeek 接口设置");
    settingsCard->resize(700, 260);
    auto *settingsLayout = new QVBoxLayout(settingsCard);
    settingsLayout->setContentsMargins(14, 8, 14, 10);
    settingsLayout->setSpacing(0);
    auto *settingsHeader = new QHBoxLayout;
    m_aiSettingsButton = new QToolButton(settingsCard);
    m_aiSettingsButton->setObjectName(QStringLiteral("aiSettingsToggle"));
    m_aiSettingsButton->setText(QStringLiteral("DeepSeek 接口设置"));
    m_aiSettingsButton->setCheckable(true);
    m_aiSettingsButton->setChecked(false);
    m_aiSettingsButton->setIcon(lineIcon(4));
    m_aiSettingsButton->setIconSize(QSize(18,18));
    m_aiSettingsButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_aiSettingsButton->setCursor(Qt::PointingHandCursor);
    m_aiKeyStatus = new QLabel(settingsCard);
    m_aiKeyStatus->setObjectName(QStringLiteral("aiKeyStatus"));
    top->addWidget(m_aiSettingsButton);
    settingsHeader->addStretch();
    settingsHeader->addWidget(m_aiKeyStatus);
    settingsLayout->addLayout(settingsHeader);

    m_aiSettingsPanel = new QFrame(settingsCard);
    m_aiSettingsPanel->setObjectName(QStringLiteral("aiSettingsPanel"));
    auto *settings = new QGridLayout(m_aiSettingsPanel);
    settings->setContentsMargins(6, 12, 6, 2);
    settings->setHorizontalSpacing(14);
    settings->setVerticalSpacing(9);
    auto keyLabel = new QLabel(QStringLiteral("DeepSeek API Key"), m_aiSettingsPanel);
    auto urlLabel = new QLabel(QStringLiteral("Base URL"), m_aiSettingsPanel);
    auto modelLabel = new QLabel(QStringLiteral("模型"), m_aiSettingsPanel);
    for (auto *label : {keyLabel, urlLabel, modelLabel}) label->setObjectName(QStringLiteral("statTitle"));
    settings->addWidget(keyLabel, 0, 0);
    settings->addWidget(urlLabel, 0, 1);
    settings->addWidget(modelLabel, 0, 2);
    m_aiApiKey = new QLineEdit(m_aiSettingsPanel);
    m_aiApiKey->setObjectName(QStringLiteral("aiApiKey"));
    m_aiApiKey->setEchoMode(QLineEdit::Password);
    m_aiApiKey->setMaxLength(512);
    m_aiApiKey->setPlaceholderText(QStringLiteral("输入 API Key，仅本次运行有效"));
    m_aiApiKey->setToolTip(QStringLiteral("密钥只保存在 UI 内存中，不写入文件、数据库或配置；关闭 UI 后自动清除。"));
    m_aiBaseUrl = new QLineEdit(QStringLiteral("https://api.deepseek.com"), m_aiSettingsPanel);
    m_aiBaseUrl->setObjectName(QStringLiteral("aiBaseUrl"));
    m_aiBaseUrl->setMaxLength(2048);
    m_aiModel = new QLineEdit(QStringLiteral("deepseek-flash"), m_aiSettingsPanel);
    m_aiModel->setObjectName(QStringLiteral("aiModel"));
    m_aiModel->setMaxLength(128);
    settings->addWidget(m_aiApiKey, 1, 0);
    settings->addWidget(m_aiBaseUrl, 1, 1);
    settings->addWidget(m_aiModel, 1, 2);
    settings->setColumnStretch(0, 3);
    settings->setColumnStretch(1, 3);
    settings->setColumnStretch(2, 2);
    auto *securityHint = new QLabel(QStringLiteral(
        "密钥仅随 AI 请求在本机三端间传递，AI 端用一次即丢弃，不会持久化。远程接口必须使用 HTTPS。"), m_aiSettingsPanel);
    securityHint->setObjectName(QStringLiteral("hintLabel"));
    securityHint->setWordWrap(true);
    settings->addWidget(securityHint, 2, 0, 1, 3);
    auto *clearKey = new QPushButton(QStringLiteral("清空密钥"), m_aiSettingsPanel);
    clearKey->setObjectName(QStringLiteral("clearAiKey"));
    settings->addWidget(clearKey, 3, 2, Qt::AlignRight);
    settingsLayout->addWidget(m_aiSettingsPanel);

    auto updateKeyStatus = [this] {
        const bool filled = !m_aiApiKey->text().isEmpty();
        m_aiKeyStatus->setText(filled ? QStringLiteral("● 已填写 · 仅本次运行有效")
            : QStringLiteral("○ 未填写 · 将尝试使用环境变量"));
        m_aiKeyStatus->setStyleSheet(QStringLiteral("color:%1;font-size:12px;")
            .arg(filled ? QStringLiteral("#34D399") : QStringLiteral("#94A3B8")));
    };
    connect(m_aiSettingsButton, &QToolButton::toggled, settingsCard, [settingsCard](bool open) {
        if (open) settingsCard->open();
    });
    connect(settingsCard, &QDialog::finished, this, [this] { m_aiSettingsButton->setChecked(false); });
    connect(m_aiApiKey, &QLineEdit::textChanged, this, updateKeyStatus);
    connect(clearKey, &QPushButton::clicked, m_aiApiKey, &QLineEdit::clear);
    updateKeyStatus();
    auto *done = new QPushButton("完成");
    settingsLayout->addWidget(done);
    connect(done, &QPushButton::clicked, settingsCard, &QDialog::accept);

    m_welcome = new QWidget;
    auto *welcome = new QVBoxLayout(m_welcome);
    welcome->setAlignment(Qt::AlignCenter);
    auto *mark = new QLabel("✦");
    mark->setStyleSheet("font-size:54px;color:#AD8EFF");
    welcome->addWidget(mark, 0, Qt::AlignCenter);
    auto *greeting = new QLabel("你好，我是 NetBar AI");
    greeting->setObjectName("pageTitle");
    welcome->addWidget(greeting, 0, Qt::AlignCenter);
    welcome->addWidget(new QLabel("今天想了解什么经营情况？"), 0, Qt::AlignCenter);
    welcome->addSpacing(24);
    auto *choices = new QGridLayout;
    const QStringList prompts{"分析所选时段的营业情况","收入趋势有哪些变化？","哪些机位收入最高？","如何提高营业收入？"};
    for (int i=0; i<prompts.size(); ++i) {
        const QString prompt = prompts[i];
        auto *button = new QPushButton(prompt);
        button->setMinimumSize(252,74);
        choices->addWidget(button, i/2, i%2);
        connect(button, &QPushButton::clicked, this, [this,prompt] { m_question->setPlainText(prompt); askAi(); });
    }
    welcome->addLayout(choices);
    layout->addWidget(m_welcome, 1);
    m_chatBrowser = new ChatBrowser(page);
    m_chatBrowser->document()->setDocumentMargin(18);
    m_chatBrowser->setObjectName(QStringLiteral("chatBrowser"));
    m_chatBrowser->setOpenExternalLinks(false);
    // AI 回复中的链接只展示，不自动访问 file:// 等本地或外部地址。
    m_chatBrowser->setOpenLinks(false);
    layout->addWidget(m_chatBrowser, 1);
    m_question = new QTextEdit(page);
    m_question->setAcceptRichText(false);
    m_question->setPlaceholderText(QStringLiteral("输入经营问题，AI 将结合报表页所选日期范围的数据回答……"));
    m_chatBrowser->hide();
    m_question->setFixedHeight(68);
    connect(m_question, &QTextEdit::textChanged, this, [this] {
        m_question->setFixedHeight(qBound(68, int(m_question->document()->size().height())+24, 150));
    });
    layout->addWidget(m_question);
    auto *actions = new QHBoxLayout;
    m_retryButton = new QPushButton(QStringLiteral("重试上一问题"), page);
    m_retryButton->setEnabled(false);
    m_aiButton = new QPushButton(QStringLiteral("发送"), page);
    m_aiButton->setProperty("primary", true);
    auto *scope = new QLabel;
    scope->setObjectName("hintLabel");
    auto updateScope = [=] { scope->setText("关联报表   " + m_fromDate->text() + "  至  " + m_toDate->text() + "    ·    AI 回答仅供参考"); };
    for (auto *date : {m_fromDate,m_toDate}) connect(date,&QDateEdit::dateChanged,scope,updateScope);
    updateScope();
    actions->addWidget(scope);
    actions->addStretch();
    actions->addWidget(m_retryButton);
    actions->addWidget(m_aiButton);
    layout->addLayout(actions);
    connect(m_aiButton, &QPushButton::clicked, this, &MainWindow::askAi);
    connect(m_retryButton, &QPushButton::clicked, this, &MainWindow::retryAi);
    return page;
}

void MainWindow::askAi() {
    if (m_aiRequestActive || (m_aiTypingTimer && m_aiTypingTimer->isActive())) {
        notify(QStringLiteral("AI 正在回答，请稍候"), QStringLiteral("info"));
        return;
    }
    const QString question = m_question->toPlainText().trimmed();
    if (question.isEmpty()) { notify(QStringLiteral("请输入要咨询的问题"), QStringLiteral("warning")); return; }
    if (m_fromDate->date()>m_toDate->date()) { notify("请先修正报表日期范围","warning"); return; }
    m_welcome->hide();
    m_chatBrowser->show();
    m_lastQuestion = question;
    m_question->clear();
    m_chatMessages.append(QJsonObject{{"role", "user"}, {"content", question}, {"state", "done"}});
    m_chatMessages.append(QJsonObject{{"role", "assistant"}, {"content", QStringLiteral("正在结合营业报表分析，请稍候……")}, {"state", "loading"}});
    m_aiRequestActive = true;
    m_aiButton->setEnabled(false);
    m_retryButton->setEnabled(false);
    renderChat();

    const qint64 from = QDateTime(m_fromDate->date(), QTime(0, 0)).toSecsSinceEpoch();
    const qint64 to = QDateTime(m_toDate->date(), QTime(23, 59, 59)).toSecsSinceEpoch();
    QJsonObject request{{"cmd", "ask_ai"}, {"question", question}, {"from", from}, {"to", to},
        {"api_key", m_aiApiKey->text()}, {"base_url", m_aiBaseUrl->text().trimmed()},
        {"model", m_aiModel->text().trimmed()}};
    const bool sent = send(std::move(request),
        [this](const QJsonObject &response) {
            m_aiRequestActive = false;
            int messageIndex = -1;
            for (int i = m_chatMessages.size() - 1; i >= 0; --i) {
                if (m_chatMessages[i]["state"].toString() == QStringLiteral("loading")) {
                    messageIndex = i;
                    break;
                }
            }
            if (!response["ok"].toBool()) {
                if (messageIndex >= 0) {
                    m_chatMessages[messageIndex]["content"] = QStringLiteral("请求失败：%1").arg(response["error"].toString());
                    m_chatMessages[messageIndex]["state"] = QStringLiteral("error");
                }
                const QString error = response["error"].toString();
                if (error.contains(QStringLiteral("密钥"), Qt::CaseInsensitive)
                    || error.contains(QStringLiteral("api"), Qt::CaseInsensitive)
                    || error.contains(QStringLiteral("key"), Qt::CaseInsensitive)) {
                    m_aiSettingsButton->setChecked(true);
                }
                m_aiButton->setEnabled(true);
                m_retryButton->setEnabled(true);
                renderChat();
                refreshStatus();
                return;
            }
            if (messageIndex >= 0) {
                beginAiTyping(response["data"].toObject()["answer"].toString(), messageIndex);
            } else {
                m_aiButton->setEnabled(true);
                renderChat();
                refreshStatus();
            }
        });
    if (!sent) {
        m_aiRequestActive = false;
        m_aiButton->setEnabled(true);
        m_retryButton->setEnabled(true);
        m_chatMessages.last()["content"] = QStringLiteral("请求未发送：服务端未连接。");
        m_chatMessages.last()["state"] = QStringLiteral("error");
        renderChat();
    }
}

void MainWindow::beginAiTyping(const QString &answer, int messageIndex) {
    m_aiTypingTimer->stop();
    m_aiFullAnswer = answer;
    m_aiTypingIndex = 0;
    m_aiTypingMessageIndex = messageIndex;
    m_chatMessages[messageIndex]["content"] = QString();
    m_chatMessages[messageIndex]["state"] = QStringLiteral("typing");
    m_aiButton->setEnabled(false);
    m_retryButton->setEnabled(false);
    m_aiStatusLabel->setText(QStringLiteral("AI 正在逐字输入……"));
    renderChat();
    if (m_aiFullAnswer.isEmpty()) finishAiTyping();
    else m_aiTypingTimer->start();
}

void MainWindow::advanceAiTyping() {
    if (m_aiTypingMessageIndex < 0 || m_aiTypingMessageIndex >= m_chatMessages.size()) {
        finishAiTyping();
        return;
    }
    ++m_aiTypingIndex;
    if (m_aiTypingIndex >= m_aiFullAnswer.size()) {
        finishAiTyping();
        return;
    }
    m_chatMessages[m_aiTypingMessageIndex]["content"] = m_aiFullAnswer.left(m_aiTypingIndex);
    renderChat();
}

void MainWindow::finishAiTyping() {
    m_aiTypingTimer->stop();
    if (m_aiTypingMessageIndex >= 0 && m_aiTypingMessageIndex < m_chatMessages.size()) {
        m_chatMessages[m_aiTypingMessageIndex]["content"] = m_aiFullAnswer;
        m_chatMessages[m_aiTypingMessageIndex]["state"] = QStringLiteral("done");
    }
    m_aiTypingMessageIndex = -1;
    m_aiTypingIndex = 0;
    m_aiFullAnswer.clear();
    m_aiButton->setEnabled(true);
    m_retryButton->setEnabled(true);
    renderChat();
    refreshStatus();
}

void MainWindow::retryAi() {
    if (m_lastQuestion.isEmpty()) return;
    m_question->setPlainText(m_lastQuestion);
    askAi();
}

void MainWindow::renderChat() {
    QString html = QStringLiteral("<html><body style='font-family:sans-serif;font-size:14px;color:#E2E8F0;'>");
    for (const QJsonObject &message : m_chatMessages) {
        const bool user = message["role"].toString() == QStringLiteral("user");
        const bool error = message["state"].toString() == QStringLiteral("error");
        const QString state = message["state"].toString();
        const QString rawContent = message["content"].toString();
        QString content;
        if (!user && !error && (state == QStringLiteral("done") || state == QStringLiteral("typing"))) {
            content = markdownFragment(rawContent);
            if (state == QStringLiteral("typing"))
                content += QStringLiteral("<span style='color:#AD93FF;'>▍</span>");
        } else {
            content = rawContent.toHtmlEscaped();
            content.replace('\n', QStringLiteral("<br>"));
        }
        const QString color = error ? QStringLiteral("#F87171") : user ? QStringLiteral("#FFFFFF") : QStringLiteral("#E2E8F0");
        const QString role = user ? QStringLiteral("我")
            : QStringLiteral("<img src=':/netbar/images/ai_avatar.png' width='24' height='24'> AI 经营助手");
        int bubblePercent = 82;
        if (user || error || state == "loading") {
            QFont bubbleFont = m_chatBrowser->font();
            bubbleFont.setPixelSize(14);
            const QFontMetrics metrics(bubbleFont);
            int textWidth = 0;
            const QStringList lines = rawContent.split(QLatin1Char('\n'));
            for (const QString &line : lines) textWidth = qMax(textWidth, metrics.horizontalAdvance(line));
            const int viewportWidth = qMax(300, m_chatBrowser->viewport()->width());
            bubblePercent = qBound(4, qCeil((textWidth + 32) * 100.0 / qMax(1,viewportWidth-36)), user ? 68 : 82);
        }
        const int spacerPercent = 100 - bubblePercent;
        if (user) {
            html += QStringLiteral("<table width='100%' cellspacing='0' cellpadding='12'>"
                "<tr><td colspan='2' align='right'><div style='color:#94A3B8;font-size:11px;'>%1</div></td></tr>"
                "<tr><td width='%2%'></td><td width='%3%' style='color:%4;'>%5</td></tr></table>")
                .arg(role).arg(spacerPercent).arg(bubblePercent).arg(color, content);
        } else {
            html += QStringLiteral("<table width='100%' cellspacing='0' cellpadding='12'>"
                "<tr><td colspan='2' align='left'><div style='color:#94A3B8;font-size:11px;'>%1</div></td></tr>"
                "<tr><td width='%2%' style='color:%3;'>%4</td><td width='%5%'></td></tr></table>")
                .arg(role, QString::number(bubblePercent), color, content, QString::number(spacerPercent));
        }
    }
    html += QStringLiteral("</body></html>");
    m_chatBrowser->document()->setDefaultStyleSheet(QStringLiteral(
        "p { margin-top:0px; margin-bottom:8px; }"
        "h1 { color:#F1F5F9; font-size:20px; margin-top:10px; margin-bottom:8px; }"
        "h2 { color:#F1F5F9; font-size:18px; margin-top:10px; margin-bottom:8px; }"
        "h3 { color:#F1F5F9; font-size:16px; margin-top:8px; margin-bottom:6px; }"
        "ul,ol { margin-top:4px; margin-bottom:8px; }"
        "a { color:#AD93FF; text-decoration:none; }"
        "pre { color:#E2E8F0; background-color:#0B1020; font-family:monospace; }"
        "blockquote { color:#CBD5E1; }"));
    m_chatBrowser->setHtml(html);
    m_chatBrowser->verticalScrollBar()->setValue(m_chatBrowser->verticalScrollBar()->maximum());
}

