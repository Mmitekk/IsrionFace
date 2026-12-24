# IsrionFace (Unreal Engine 5.9)

Плагин настройки лицевых материалов, управления глазами (пресеты + числовая шкала `0..10`), текстового/аудио-липсинка и встроенного агентского скилла **UE 5.9 AI Assistant / MCP** (`isrion-face-rig`) для персонажей Tripo 3D.

## Возможности
- **Материалы лица в плагине (`/IsrionFace/Materials/` и `/IsrionFace/Textures/`)**:
  - `M_IsrionFace_Eyelashes` — 3D альфа-ресницы (`LashTint`, `LashAlphaClip`, `LashRoughness`)
  - `M_IsrionFace_Teeth` — зубы и дёсны с мягкой компенсацией тени рта (`TeethTint`, `TeethAmbientFill`, `TeethRoughness`, `TeethSpecular`)
  - `M_IsrionFace_MouthInterior`, `M_IsrionFace_InnerLip`, `M_IsrionFace_Tongue`
- **Пошаговый мастер персонажа (`Tools → Isrion Face`, тулбар `SkeletalMesh Editor`, ПКМ в Content Browser)**:
  - **Шаг 1 — Выбор:** авто-диагностика меша (`Морфы 9/9`, слоты `M_IsrionFace_*`, профиль) и умная кнопка перехода к нужному шагу
  - **Шаг 2 — AI-риг (`isrion-face-rig`):** готовый промпт для UE 5.9 AI Assistant с копированием в 1 клик, обновление скилла с GitHub и кнопка повторной проверки меша
  - **Шаг 3 — Материалы:** защита от применения к неподготовленному мешу с чужой UV-развёрткой, авто-бэкап исходных слотов меша и кнопка отката в 1 клик, создание `MI_*` в `FaceMaterials/`
  - **Шаг 4 — Глаза, Липсинк и Профиль:** выбор пресета/шкалы `0..10`, превью морфов, сохранение `DA_<Имя>_FaceProfile` (+ авто-бэкап) и памятка подключения в Blueprint
  - **Вкладка «Сервис»:** глобальные настройки, JSON-бэкап/восстановление персонажа и Project Settings (`Saved/IsrionFace/` + история в `Backups/`), обновление скилла и пересборка мастер-материалов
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
- `1.4.0` — Точная 3D-привязка ресниц по реальному контуру открытого века (исчез вылет ресниц в воздух на внешнем уголке), расширенная 14-зубая дуга на всю ширину рта без чёрных щелей по бокам, полноценный объёмный анатомический язык с центральной бороздкой и дном полости рта
- `1.3.0` — Крупное улучшение качества геометрии и морфов в скилле `build_face_rig.py`: защита отдельных 3D-глаз от деформации при моргании + `eyeball_forward_mm`, сабдив верхнего века и широкая анатомическая дуга `broad_eyelid_arch` (без стягивания в одну точку), динамический `JAW_PIVOT` и близкая посадка зубов/дёсен без протыкания подбородка, плавное C1-затухание весов к реальным уголкам губ (без разрывов и артефактов)
- `1.2.1` — Исправлен 100x-масштаб костей (`scale=(100,100,100)` на `root`/`HairSocket`) при экспорте зариганных UE SkeletalMesh из Blender (`inspect_face_grid.py` + `build_face_rig.py` теперь работают в нативных UE-сантиметрах `scale_length=0.01`, `scale=1.0`), добавлен мастер `M_IsrionFace_GltfMorphBase` с поддержкой Morph Targets
- `1.2.0` — Пошаговый мастер настройки (Шаги 1→2→3→4 + вкладка Сервис), копирование готового промпта для UE 5.9 AI Assistant, защита от поломки чужих UV-ресниц и 1-клик откат исходных слотов меша
- `1.1.0` — JSON-бэкап и восстановление настроек персонажа и глобальных пресетов/таблицы букв (`Saved/IsrionFace/` + история в `Backups/`)
- `1.0.0` — Unreal Engine 5.9 (`Win64`), 5 мастер-материалов, пресеты и шкала глаз `0..10`, текстовый/аудио-липсинк, встроенный скилл UE 5.9 AI Assistant & MCP
