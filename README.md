# IsrionFace (Unreal Engine 5.9)

Плагин настройки лицевых материалов, управления глазами (пресеты + числовая шкала `0..10`), текстового/аудио-липсинка и встроенного агентского скилла **UE 5.9 AI Assistant / MCP** (`isrion-face-rig`) для персонажей Tripo 3D.

## Возможности
- **Материалы лица в плагине (`/IsrionFace/Materials/` и `/IsrionFace/Textures/`)**:
  - `M_IsrionFace_Eyelashes` — 3D альфа-ресницы (`LashTint`, `LashAlphaClip`, `LashRoughness`)
  - `M_IsrionFace_Teeth` — зубы и дёсны с мягкой компенсацией тени рта (`TeethTint`, `TeethAmbientFill`, `TeethRoughness`, `TeethSpecular`)
  - `M_IsrionFace_MouthInterior`, `M_IsrionFace_InnerLip`, `M_IsrionFace_Tongue`
- **Панель персонажа (`Tools → Isrion Face`, тулбар `SkeletalMesh Editor`, ПКМ в Content Browser)**:
  - Индивидуальная настройка цветов/параметров материалов с созданием `MI_*` в `FaceMaterials/` рядом с мешем
  - Выбор пресета глаз по умолчанию или числовой шкалы `0..10`, персональные множители частоты/скорости моргания и липсинка
  - Сохранение в DataAsset-профиль `DA_<Имя>_FaceProfile`
  - Кнопка **«Обновить скилл из репозитория»** с горячей перезагрузкой в UE 5.9 AI Assistant / MCP
  - **Бэкап и восстановление (JSON)** — по единому стандарту с `IsrionCloth` и `IsrionAutoRig`: сохранение/загрузка настроек конкретного персонажа (`Saved/IsrionFace/<Mesh>_<CRC32>.face.json`) и глобальных пресетов/таблицы букв (`Saved/IsrionFace/GlobalSettings.isrionface.json`) + автоматическая история снимков с датой в `Saved/IsrionFace/Backups/`
- **Глобальные настройки (`Project Settings → Plugins → Isrion Face`)**:
  - Редактируемая библиотека пресетов/реакций глаз (`Normal`, `Sleep`, `Tired`, `Talking`, `Nervous`, `Focusing`, `Darkness`, `EyeIrritation`, `Unconscious` + любые пользовательские)
  - Настраиваемая числовая шкала активности глаз **0..10** (`0` = глаза закрыты, `1` = очень редко, `5` = норма, `8..10` = часто и быстро)
  - Редактируемая глобальная таблица букв (русский + английский + пунктуация) для текстового липсинка
  - Ссылка на репозиторий скиллов (`https://github.com/Mmitekk/IsrionFace.git`, `Skills/isrion-face-rig`)
- **Рантайм-компонент `UIsrionFaceComponent`** (Blueprint-ноды):
  - `SetEyeStatePreset(PresetName, BlendTime)`
  - `SetEyeActivityLevel(0..10, BlendTime)` / `ClearEyeActivityLevel`
  - `SetEyesClosed(bClosed, BlendTime)` / `SetEyeBlinkOverride(...)` / `TriggerBlink` / `ResetEyeStateToDefault`
  - `SpeakText(Text, DurationSeconds, CharsPerSecond)` / `StopSpeaking`
  - `BindAudioComponent(AudioComponent)` / `SetAudioLipSyncLevel(0..1)`
  - `SetExpressionMorph(MorphName, TargetWeight, BlendTime)` / `ClearAllExpressions`
- **Встроенный скилл UE 5.9 AI Assistant & MCP (`Skills/isrion-face-rig/`)**:
  - Автоматически регистрируется при запуске редактора через `Content/Python/init_unreal.py` как `IsrionFaceRigSkill` (`@agent_skill`)
  - Обновляется в 1 клик из этого репозитория прямо из панели **Isrion Face** без перезапуска редактора

## Командлет сборки и проверки
```powershell
UnrealEditor-Cmd.exe KingdomOfIsrion.uproject -run=IsrionFaceInspect -BuildMasterAssets -SetupMesh=/Game/FaceAnimTest/SKM_Sofia_VarC_Polished.SKM_Sofia_VarC_Polished -RunTests
```

## Версия
- `1.1.0` — JSON-бэкап и восстановление настроек персонажа и глобальных пресетов/таблицы букв (`Saved/IsrionFace/` + история в `Backups/`)
- `1.0.0` — Unreal Engine 5.9 (`Win64`), 5 мастер-материалов, пресеты и шкала глаз `0..10`, текстовый/аудио-липсинк, встроенный скилл UE 5.9 AI Assistant & MCP
