# Phantom Launcher

Лаунчер Minecraft Java Edition для Windows. Phantom объединяет выбор версии игры, библиотеку установок и доступ к модам в одном окне. Основа проекта — Prism Launcher 12.0.0.

[![Скачать Phantom для Windows x64](https://img.shields.io/badge/Скачать-Windows%20x64-9855ED)](https://github.com/AlmaznayaPsina/PhantomLauncher/releases)

Предварительные сборки до первого релиза доступны в [GitHub Actions](https://github.com/AlmaznayaPsina/PhantomLauncher/actions/workflows/phantom-windows.yml). Откройте успешный запуск и скачайте артефакт `PhantomLauncher-Windows-x64.zip`. GitHub может попросить войти в аккаунт.

## Windows 11 x64

1. Распакуйте весь архив в отдельную папку, например `C:\Games\PhantomLauncher`.
2. Запустите `PhantomLauncher.exe`. Если Windows сообщает об отсутствии библиотеки MSVC, установите [Microsoft Visual C++ Redistributable x64](https://aka.ms/vc14/vc_redist.x64.exe).
3. Войдите в Microsoft-аккаунт с Minecraft Java Edition. Выберите версию в разделе Vanilla или создайте установку из библиотеки. Java для игры можно настроить в лаунчере.

Portable-версия хранит конфигурацию, аккаунты, игры и кэш в `PhantomData` рядом с программой. Собственные файлы следует хранить отдельно от распакованного архива или сохранять папку `PhantomData` при обновлении. Phantom не подхватывает данные Prism Launcher, PolyMC или предыдущей пробной сборки автоматически. Установки можно перенести явно через экспорт и импорт ZIP или Modrinth-пакета.

## Возможности

- Версии Minecraft по группам, создание и запуск Vanilla, библиотека установок и сборок.
- Управление Java и оперативной памятью, Microsoft-авторизация, Forge, Fabric, NeoForge и Quilt.
- Тематические запросы в существующих каталогах Modrinth и CurseForge. Для отдельных модов сначала выберите установку с совместимым загрузчиком.
- Личный список серверов по категориям, избранное и запуск выбранной установки с адресом сервера.
- Управление локальными мирами, скинами, темами, журналами и настройками.
- [Локальные баннеры](program_info/phantom-banners/README.md) и отключаемые переходы.

## В разработке

Публичные каталоги серверов и карт, отдельный мастер импорта профиля и собственные тематические изображения. Текущий статус описан в [PROGRESS.md](PROGRESS.md), планы — в [ROADMAP.md](ROADMAP.md), изменения — в [CHANGELOG.md](CHANGELOG.md).

## Лицензия

Код распространяется под [GNU GPL v3](LICENSE). Phantom — самостоятельный форк [Prism Launcher](https://github.com/PrismLauncher/PrismLauncher). Уведомления об авторстве, лицензии ресурсов и сторонних компонентов сохранены в [COPYING.md](COPYING.md) и в исходниках.
