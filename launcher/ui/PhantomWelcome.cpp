// Modified by Phantom Launcher on 2026-12-19.
// Modified by Phantom Launcher on 2026-12-12.
// SPDX-License-Identifier: GPL-3.0-only
#include "PhantomMotion.h"
#include "PhantomWelcome.h"

#include <QAbstractItemView>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QLineEdit>
#include <QRegularExpressionValidator>
#include <QPainter>
#include <QPushButton>
#include <QStyleOptionButton>
#include <QToolButton>
#include <QVBoxLayout>

#include "Application.h"
#include "FileSystem.h"
#include "PhantomVisuals.h"
#include "minecraft/auth/AccountList.h"
#include "settings/SettingsObject.h"
#include "translations/TranslationsModel.h"
#include "ui/dialogs/MSALoginDialog.h"
#include "ui/themes/ThemeManager.h"

namespace {

class ShortcutCheckBox final : public QCheckBox {
   protected:
    void paintEvent(QPaintEvent* event) override
    {
        QCheckBox::paintEvent(event);
        if (!isChecked())
            return;
        QStyleOptionButton options;
        initStyleOption(&options);
        const auto center = style()->subElementRect(QStyle::SE_CheckBoxIndicator, &options, this).center();
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(Qt::white, 1.5, Qt::SolidLine, Qt::RoundCap));
        const QPoint check[]{ center + QPoint(-4, 0), center + QPoint(-1, 3), center + QPoint(4, -3) };
        painter.drawPolyline(check, 3);
    }
};

QIcon themePreview(bool light)
{
    QPixmap image(180, 62);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(light ? QColor("#F2F2F6") : QColor(PhantomVisuals::canvas));
    painter.drawRoundedRect(image.rect(), 7, 7);
    painter.setBrush(light ? QColor("#DCDCE7") : QColor("#30303D"));
    painter.drawRoundedRect(QRect(10, 10, 38, 42), 4, 4);
    painter.setBrush(QColor(PhantomVisuals::accent));
    painter.drawRoundedRect(QRect(58, 40, 112, 12), 4, 4);
    painter.end();
    return QIcon(image);
}

QPixmap microsoftMark()
{
    QPixmap image(25, 25);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.fillRect(0, 0, 11, 11, QColor("#F25022"));
    painter.fillRect(14, 0, 11, 11, QColor("#7FBA00"));
    painter.fillRect(0, 14, 11, 11, QColor("#00A4EF"));
    painter.fillRect(14, 14, 11, 11, QColor("#FFB900"));
    painter.end();
    return image;
}

bool createLocalProfile(Application& app, QWidget* parent, bool russian, bool light)
{
    const auto textFor = [russian](const char* ru, const char* en) {
        return QString::fromUtf8(russian ? ru : en);
    };
    QDialog panel(parent);
    PhantomMotion::fadeWindow(&panel, PhantomMotion::reveal);
    panel.setObjectName("phantomWelcome");
    panel.setWindowTitle("Phantom Launcher");
    panel.setStyleSheet(PhantomVisuals::styleSheet(light));
    panel.setFixedWidth(440);
    auto* layout = new QVBoxLayout(&panel);
    layout->setContentsMargins(30, 26, 30, 26);
    layout->setSpacing(13);
    auto* symbol = new QLabel;
    symbol->setPixmap(PhantomVisuals::icon(PhantomVisuals::Icon::Profile).pixmap(45, 45));
    layout->addWidget(symbol, 0, Qt::AlignHCenter);
    auto* title = PhantomVisuals::label(textFor("Создание локального аккаунта", "Create a local account"), "phantomHeading");
    title->setAlignment(Qt::AlignCenter);
    layout->addWidget(title);
    auto* hint = PhantomVisuals::label(textFor("Выберите игровой никнейм.", "Choose your Minecraft username."), "phantomMuted");
    layout->addWidget(hint);
    auto* nick = new QLineEdit;
    nick->setObjectName("phantomField");
    nick->setMaxLength(16);
    nick->setPlaceholderText(textFor("Ваш никнейм", "Your username"));
    nick->setAccessibleName(nick->placeholderText());
    nick->setValidator(new QRegularExpressionValidator(QRegularExpression(QStringLiteral("[A-Za-z0-9_]{3,16}")), nick));
    layout->addWidget(nick);
    auto* proceed = new PhantomMotion::Button(textFor("Продолжить", "Continue"));
    proceed->setObjectName("phantomPrimary");
    proceed->setDefault(true);
    proceed->setEnabled(false);
    layout->addWidget(proceed);
    QObject::connect(nick, &QLineEdit::textChanged, &panel, [nick, proceed] { proceed->setEnabled(nick->hasAcceptableInput()); });

    bool created = false;
    QObject::connect(proceed, &QPushButton::clicked, &panel, [&] {
        if (created) {
            panel.accept();
            return;
        }
        if (!nick->hasAcceptableInput())
            return;
        auto account = MinecraftAccount::createOffline(nick->text());
        if (!account)
            return;
        app.accounts()->addAccount(account);
        app.accounts()->setDefaultAccount(account);
        created = true;
        symbol->setPixmap(PhantomVisuals::icon(PhantomVisuals::Icon::Check).pixmap(45, 45));
        title->setText(textFor("Локальный аккаунт создан", "Local account created"));
        hint->setText(textFor("Вы можете пользоваться лаунчером без входа в Microsoft.",
                              "You can use the launcher without signing in to Microsoft."));
        nick->hide();
        auto* info = new QFrame;
        info->setObjectName("phantomPanel");
        auto* warning = new QVBoxLayout(info);
        auto* warningTitle = PhantomVisuals::label(textFor("Ограничения локального аккаунта", "Local account limitations"), "phantomHeading");
        warningTitle->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);
        warning->addWidget(warningTitle);
        warning->addWidget(PhantomVisuals::label(textFor(
            "Некоторые возможности Minecraft будут недоступны. Например, подключение к Hypixel и другим серверам, требующим официальной авторизации.",
            "Some Minecraft features will be unavailable, such as joining Hypixel or other servers that require official authentication.")));
        warning->addWidget(PhantomVisuals::label(textFor(
            "Для локальной игры нужна лицензия Minecraft и уже загруженные файлы установки. Вход в Microsoft для запуска не требуется.",
            "Local play requires a Minecraft license and an existing installation with all game files. You can launch it without signing in to Microsoft.")));
        layout->insertWidget(layout->count() - 1, info);
        layout->insertWidget(layout->count() - 1, PhantomVisuals::label(textFor(
            "Подключить аккаунт Microsoft можно в любое время в разделе «Профиль».",
            "You can connect a Microsoft account at any time in Profile."), "phantomMuted"));
        proceed->setText(textFor("Понятно", "Got it"));
        layout->activate();
        panel.adjustSize();
    });
    panel.exec();
    return created;
}

bool createLauncherShortcut(Application& app)
{
    const auto desktop = FS::getDesktopDir();
    if (desktop.isEmpty())
        return false;
    const auto path = FS::PathCombine(desktop, "Phantom Launcher");
#ifdef Q_OS_WIN
    const auto extension = ".lnk";
#elif defined(Q_OS_MACOS)
    const auto extension = ".app";
#else
    const auto extension = ".desktop";
#endif
    if (QFileInfo::exists(path + extension))
        return true;
    const auto executable = QCoreApplication::applicationFilePath();
    return !FS::createShortcut(path, executable, { "--dir", app.dataRoot() }, "Phantom Launcher", {}).isEmpty();
}

}  // namespace

bool showPhantomWelcome(Application& app)
{
    auto* settings = app.settings();
    QDialog welcome;
    PhantomMotion::fadeWindow(&welcome, PhantomMotion::reveal);
    welcome.setObjectName("phantomWelcome");
    welcome.setWindowTitle("Phantom Launcher");
    welcome.setWindowIcon(QIcon(":/phantom.svg"));
    welcome.resize(540, 580);
    auto* layout = new QVBoxLayout(&welcome);
    layout->setContentsMargins(32, 30, 32, 30);
    layout->setSpacing(13);

    auto* logo = new QLabel;
    logo->setPixmap(QIcon(":/phantom.svg").pixmap(60, 60));
    layout->addWidget(logo, 0, Qt::AlignHCenter);
    auto* title = PhantomVisuals::label({}, "welcomeTitle");
    title->setAlignment(Qt::AlignCenter);
    layout->addWidget(title);
    auto* intro = PhantomVisuals::label({}, "phantomMuted");
    intro->setAlignment(Qt::AlignCenter);
    layout->addWidget(intro);
    layout->addSpacing(12);

    auto* languageRow = new QHBoxLayout;
    auto* languageLabel = PhantomVisuals::label({});
    languageRow->addWidget(languageLabel, 1);
    auto* language = new QComboBox;
    language->setObjectName("phantomField");
    language->setMinimumWidth(146);
    language->addItem("Русский", "ru");
    language->addItem("English", "en_US");
    language->setCurrentIndex(QLocale::system().language() == QLocale::Russian ? 0 : 1);
    languageLabel->setBuddy(language);
    PhantomVisuals::prepareComboBox(language);
    languageRow->addWidget(language);
    layout->addLayout(languageRow);

    auto* appearance = PhantomVisuals::label({}, "phantomMuted");
    layout->addWidget(appearance);
    auto* themes = new QHBoxLayout;
    auto* themeGroup = new QButtonGroup(&welcome);
    for (const bool light : { false, true }) {
        auto* button = new QToolButton;
        button->setObjectName("welcomeTheme");
        button->setText(light ? "Phantom Light" : "Phantom Dark");
        button->setIcon(themePreview(light));
        button->setIconSize(QSize(180, 62));
        button->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        button->setCheckable(true);
        themeGroup->addButton(button, light ? 1 : 0);
        button->setChecked(!light);
        themes->addWidget(button, 1);
    }
    layout->addLayout(themes);
    layout->addSpacing(8);

    auto* account = new QFrame;
    account->setObjectName("phantomPanel");
    auto* accountRow = new QHBoxLayout(account);
    accountRow->setContentsMargins(16, 15, 16, 15);
    auto* accountLogo = new QLabel;
    accountLogo->setPixmap(microsoftMark());
    accountRow->addWidget(accountLogo);
    auto* accountCopy = new QVBoxLayout;
    accountCopy->setSpacing(3);
    auto* accountTitle = PhantomVisuals::label({}, "phantomHeading");
    auto* accountHint = PhantomVisuals::label({}, "phantomMuted");
    accountCopy->addWidget(accountTitle);
    accountCopy->addWidget(accountHint);
    accountRow->addLayout(accountCopy, 1);
    auto* signIn = new PhantomMotion::Button;
    signIn->setObjectName("phantomSecondary");
    signIn->setAutoDefault(false);
    accountRow->addWidget(signIn);
    layout->addWidget(account);
    account->setVisible(app.capabilities().testAnyFlags(Application::SupportsMSA));

    auto* shortcut = new ShortcutCheckBox;
    shortcut->setObjectName("welcomeShortcut");
    shortcut->setChecked(true);
    layout->addWidget(shortcut);
    auto* status = PhantomVisuals::label({}, "phantomMuted");
    status->hide();
    layout->addWidget(status);
    layout->addStretch();
    auto* start = new PhantomMotion::Button;
    start->setObjectName("phantomPrimary");
    start->setMinimumHeight(44);
    start->setDefault(true);
    layout->addWidget(start);

    const auto copy = [language](const char* ru, const char* en) {
        return QString::fromUtf8(language->currentIndex() == 0 ? ru : en);
    };
    const auto refreshCopy = [&] {
        title->setText(copy("Добро пожаловать в Phantom", "Welcome to Phantom"));
        intro->setText(copy("Настрой лаунчер под себя.", "Make the launcher yours."));
        languageLabel->setText(copy("Язык интерфейса", "Interface language"));
        language->setAccessibleName(languageLabel->text());
        appearance->setText(copy("Оформление", "Appearance"));
        accountTitle->setText(copy("Аккаунт Microsoft", "Microsoft account"));
        const bool signedIn = app.accounts()->anyAccountIsValid();
        accountHint->setText(signedIn ? copy("Аккаунт подключён.", "Account connected.")
                                      : copy("Можно подключить позже в профиле.", "You can connect later in your profile."));
        signIn->setText(copy("Войти", "Sign in"));
        signIn->setVisible(!signedIn);
        shortcut->setText(copy("Создать ярлык на рабочем столе", "Create desktop shortcut"));
        start->setText(copy("Начать пользоваться Phantom", "Get started"));
        status->setText(copy("Не удалось создать ярлык. Сними галочку, чтобы продолжить.",
                             "The shortcut could not be created. Uncheck the option to continue."));
    };
    const auto preview = [&] {
        const bool light = themeGroup->checkedId() == 1;
        welcome.setStyleSheet(PhantomVisuals::styleSheet(light) + QStringLiteral(R"(
            QLabel#welcomeTitle { font-size: 27px; font-weight: bold; color: %1; }
            QToolButton#welcomeTheme { padding: 10px 12px; background: %2; color: %1; border: 2px solid %3; border-radius: 9px; }
            QToolButton#welcomeTheme:checked, QToolButton#welcomeTheme:focus { border-color: #9855ED; }
            QToolButton#welcomeTheme:hover { background: %4; }
            QCheckBox#welcomeShortcut { color: %1; spacing: 9px; }
            QCheckBox#welcomeShortcut::indicator { width: 15px; height: 15px; border: 1px solid #9855ED; border-radius: 4px; background: %2; }
            QCheckBox#welcomeShortcut::indicator:checked { background: #8544D0; }
            QCheckBox#welcomeShortcut:focus { color: %5; }
        )").arg(PhantomVisuals::tone(PhantomVisuals::textColor, light), PhantomVisuals::tone(PhantomVisuals::surface, light),
                PhantomVisuals::tone("#343440", light), PhantomVisuals::tone("#252531", light),
                PhantomVisuals::tone(PhantomVisuals::focusColor, light)));
    };
    QObject::connect(language, &QComboBox::currentIndexChanged, &welcome, refreshCopy);
    QObject::connect(themeGroup, &QButtonGroup::idClicked, &welcome, preview);
    QObject::connect(signIn, &QPushButton::clicked, &welcome, [&] {
        app.translations()->selectLanguage(language->currentData().toString());
        if (auto result = MSALoginDialog::newAccount(&welcome)) {
            app.accounts()->addAccount(result);
            app.accounts()->setDefaultAccount(result);
            refreshCopy();
        }
    });
    QObject::connect(start, &QPushButton::clicked, &welcome, [&] {
        if (shortcut->isChecked() && !createLauncherShortcut(app)) {
            status->show();
            return;
        }
        if (app.accounts()->count() == 0 &&
            !createLocalProfile(app, &welcome, language->currentIndex() == 0, themeGroup->checkedId() == 1))
            return;
        welcome.accept();
    });

    refreshCopy();
    preview();
    if (welcome.exec() != QDialog::Accepted)
        return false;

    const auto lang = language->currentData().toString();
    const bool light = themeGroup->checkedId() == 1;
    settings->set("Language", lang);
    settings->set("ApplicationTheme", light ? "bright" : "dark");
    settings->set("IconTheme", light ? "flat" : "flat_white");
    settings->set("PhantomDesktopShortcut", shortcut->isChecked());
    settings->set("PhantomWelcomeState", "complete");
    app.translations()->selectLanguage(lang);
    if (lang == "ru")
        app.translations()->updateLanguage(lang);
    return true;
}
