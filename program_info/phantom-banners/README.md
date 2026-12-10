# Локальные баннеры Phantom Launcher

Поместите свои скриншоты в папку `banners` внутри каталога данных Phantom. В portable-сборке это `PhantomData/banners` рядом с `PhantomLauncher.exe`. В установке каталог данных можно открыть из меню папок. Поддерживаются PNG, JPG, JPEG и WebP. Изображения кадрируются по центру. Рекомендуются широкие кадры от 1600 пикселей по ширине с главным объектом ближе к центру.

| Подпапка | Имена файлов без расширения |
|---|---|
| `vanilla` | `minecraft` |
| `mods` | `vanilla-plus`, `rpg`, `survival`, `hardcore`, `technology`, `magic`, `optimization` |
| `servers` | `survival`, `rpg`, `anarchy`, `minigames`, `skyblock`, `private` |
| `maps` | `skyblock`, `one-block`, `adventure`, `horror`, `parkour`, `puzzles`, `survival` |

Например, для RPG-модов используйте `PhantomData/banners/mods/rpg.png`. Баннер обновится при следующем выборе категории. Без изображения лаунчер рисует нейтральную заглушку.

## Discover

Для заставки Discover используйте `banners/discover/minecraft-wide.jpg` и `banners/discover/minecraft-compact.jpg`. Общий `minecraft.jpg` используется, когда отдельный кадр отсутствует. Такой же суффикс можно поставить у баннеров других разделов.

Рядом можно положить `minecraft.json` с координатами интересующей точки кадра от 0 до 1. Координата `x` идёт слева направо, `y` — сверху вниз.

```json
{
  "wide": { "x": 0.62, "y": 0.46 },
  "compact": { "x": 0.64, "y": 0.35 }
}
```
