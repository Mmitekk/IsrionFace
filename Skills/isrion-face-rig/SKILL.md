---
name: isrion-face-rig
description: Добавляет базовую лицевую анимацию (моргание Вариант C, 3D альфа-ресницы вместо плоских пластин Tripo, чистый разрез губ, полость рта, верхние/нижние зубы с дёснами, язык и 9 Morph Targets для моргания и липсинка) любому Tripo-персонажу в проекте UE 5.9 KingdomOfIsrion с автоматической привязкой материалов и профиля плагина IsrionFace. Применять при запросах «сделай лицо / моргание / липсинк / ресницы / зубы для <персонажа>», «подготовь лицо Tripo-модели», «добавь морфы лица», «isrion-face-rig».
---

# Isrion Face Rig — конвейер подготовки лица Tripo-персонажа (UE 5.9 + Blender 5.3 + IsrionFace)

Этот скилл автоматизирует то, что невозможно надёжно сделать вслепую без визуальной проверки: индивидуальную хирургию лица конкретного монолитного Tripo-персонажа (очистку скрытого внутреннего кармана рта Tripo, зашивку микро-дырок кожи, замену грубых пластин ресниц на 3D-ленты с альфа-волосками, чистый разрез губ, вставку зубов/дёсен/языка, запекание 9 морфов и визуальную макро-приёмку), с последующим импортом в UE 5.9 и подключением к плагину **IsrionFace** (`/IsrionFace/`).

## Окружение проекта и интеграция с UE 5.9 AI Assistant / MCP
- Репозиторий плагина и скилла: `https://github.com/Mmitekk/IsrionFace` (папка `Skills/isrion-face-rig`, обновляется в 1 клик кнопкой **«Обновить скилл из репозитория»** в панели `Tools -> Isrion Face`).
- Проект UE 5.9: `C:\UE\KingdomOfIsrion\KingdomOfIsrion.uproject`
- Внутри **UE 5.9 AI Assistant** этот скилл зарегистрирован автоматически как `IsrionFaceRigSkill` (через `Plugins/IsrionFace/Content/Python/init_unreal.py`): выполняйте операции UE напрямую в Python редактора, а Blender вызывайте через `subprocess`.
- Для внешних AI-агентов: MCP-сервер редактора `http://127.0.0.1:8002/mcp` (скрипт `<SKILL_DIR>/scripts/ue_mcp_client.py`).
- Blender: `I:\SteamLibrary\steamapps\common\Blender\blender.exe` (5.3.x).
- Плагин настройки и рантайма: `Plugins/IsrionFace` (мастер-материалы и текстуры в `/IsrionFace/Materials/` и `/IsrionFace/Textures/`).

## Стандартные 9 Morph Targets (совместимы с `UIsrionFaceComponent`)
- Глаза (Вариант C — монолитная инвагинация + синхронное скольжение/изгиб 3D-ресниц):
  - `eyeBlinkLeft`, `eyeBlinkRight`, `eyeBlinkBoth`
- Липсинк и мимика:
  - `jawOpen` (звуки А/Я/A)
  - `viseme_O` (звуки О/Ё/У/Ю/O/U/W)
  - `viseme_E` (звуки Е/Э/И/Ы/Й/E/I/Y)
  - `viseme_PP` (звуки П/Б/М/P/B/M)
  - `viseme_FF` (звуки Ф/В/F/V)
  - `mouthSmile` (улыбка / эмоция)

## Стандартные слоты материалов лица (подхватываются плагином `IsrionFace`)
- `M_IsrionFace_Eyelashes` → `/IsrionFace/Materials/M_IsrionFace_Eyelashes`
- `M_IsrionFace_Teeth` → `/IsrionFace/Materials/M_IsrionFace_Teeth`
- `M_IsrionFace_MouthInterior` → `/IsrionFace/Materials/M_IsrionFace_MouthInterior`
- `M_IsrionFace_InnerLip` → `/IsrionFace/Materials/M_IsrionFace_InnerLip`
- `M_IsrionFace_Tongue` → `/IsrionFace/Materials/M_IsrionFace_Tongue`

---

## Пошаговый алгоритм работы

### Шаг 1. Экспорт исходного меша и текстуры из UE 5.9 через MCP
1. Определите целевой ассет персонажа:
   - Если это **уже зариганный `USkeletalMesh`** из `IsrionAutoRig` (56-костный скелет `head`, `pelvis`, одежда/ткань) — экспортируйте его в FBX **вместе со скелетом и skin weights** (`AssetExportTask`). Скрипт `build_face_rig.py` сохранит всю исходную арматуру и веса тела, а новые вершины (ресницы, рот, зубы, язык) автоматически привяжет `1.0` к кости `head`!
   - Если это **сырой `UStaticMesh` из `/Game/TripoModels/...` с включённым Nanite**: **НИКОГДА** не экспортируйте Nanite Fallback (в нём всего ~4k треугольников и рваные глаза!). Сначала продублируйте во временный ассет, выключите `nanite_settings.enabled = False` через `StaticMeshEditorSubsystem.set_nanite_settings(..., apply_changes=True)`, экспортируйте полный HiRes (~40–50k tris) FBX + `BaseColorTex.png`, затем удалите временный дубликат.

### Шаг 2. Снятие координатной сетки лица (`scripts/inspect_face_grid.py`)
Запустите:
```powershell
& "I:\SteamLibrary\steamapps\common\Blender\blender.exe" --background --python "<SKILL_DIR>\scripts\inspect_face_grid.py" -- --fbx "<path_to_fbx>" --tex "<path_to_basecolor.png>" --out "<work_dir>"
```
Скрипт:
- Определит, уже зариганный это меш (со скелетом) или сырой StaticMesh (для сырого — отмасштабирует к целевому росту, по умолчанию `1.70 м`, если не указано `--keep-scale`).
- Отрендерит ортографический анфас `face_front_grid.png` с 2-мм и 1-см координатной сеткой + профиль `face_side.png` + макро-вид правого глаза `eye_macro_34.png`.
- **ОБЯЗАТЕЛЬНО** откройте `face_front_grid.png` и `eye_macro_34.png` инструментом `read_file` и глазами снимите точные координаты для JSON-конфига:
  - `eye_r` (левый на картинке, `-X`): `x_min`, `x_max`, `z_top`, `z_bot`, `z_out`, `z_in`
  - `eye_l` (правый на картинке, `+X`): `x_min`, `x_max`, `z_top`, `z_bot`, `z_out`, `z_in`
  - `mouth`: `x_min`, `x_max`, `z_seam` (линия смыкания губ), `jaw_pivot`
  - `eyelash_mode`: `"replace_cards"` (для женских/выразительных персонажей или если у Tripo плоские дуги ресниц) или `"tuck_only"` (для мужских персонажей без длинных ресниц).

### Шаг 3. Сборка лица в Blender (`scripts/build_face_rig.py`)
Запишите `face_config.json` в рабочую папку и запустите:
```powershell
& "I:\SteamLibrary\steamapps\common\Blender\blender.exe" --background --python "<SKILL_DIR>\scripts\build_face_rig.py" -- --config "<work_dir>\face_config.json"
```
Скрипт выполнит:
1. Автоматически определит отдельные 3D-глаза (слоты `*Eye*`, например `MI_*_Eyes_*`) — защитит их от деформации при моргании (`role = 20`) и при необходимости выдвинет их вперёд (`eyeball_forward_mm`), чтобы зрачки не казались утопленными в глазнице.
2. Уберёт старые пластины ресниц (`remove_old_lash_faces: true`) или утопит плоские дуги Tripo в кожу, **автоматически подразделит полосу верхнего века (`subdivide_edges`)** для плавной широкой дуги моргания/сна (`broad_eyelid_arch` — без стягивания в одну центральную точку!), и построит 4 гладкие 3D-ленты альфа-ресниц **точно по реальному 3D-контуру века** (`extract_socket_lid_curves`, с естественным уходом назад к внешнему уголку глаза без вылета в воздух).
3. Зачистит скрытый внутренний карман рта Tripo, сделает чистый разрез губ с релаксацией уголков, построит расширенный `MouthBag`, **широкую 14-зубую дугу** на всю ширину рта (без чёрных пустот по бокам и без протыкания подбородка) и **полноценный объёмный 3D-язык с центральной бороздкой и дном полости рта**.
4. Запечёт 9 Morph Targets с динамическим `JAW_PIVOT` относительно реального `lip_front_y`, синхронным ходом нижних зубов (`0.88`) и плавным затуханием весов к фактическим уголкам разреза (`dist_inward_from_corner`, без 13× разрыва полигонов в углах губ).
5. Экспортирует FBX в нативных UE-сантиметрах (`scale_length=0.01`, `arm.scale=(1,1,1)`, `FBX_SCALE_NONE`) с сохранением исходной арматуры/весов.

### Шаг 4. Обязательная визуальная приёмка макро-рендеров (КРИТИЧНО!)
Откройте все 4 `verify_*.png` через `read_file` и проверьте:
- [ ] **Глаза открыты (`verify_open.png`, `verify_eye_34.png`)**: нет чёрных дырок в уголках глаз / у переносицы, ресницы плавно идут по контуру века без плоских дуг Tripo.
- [ ] **Моргание (`verify_blink_open.png`)**: оба глаза полностью закрываются, ресницы опускаются вместе с веком без клиппинга.
- [ ] **Рот макро (`verify_mouth_macro.png`)**: нет рваных бежевых столбов внутри рта, нет диагонального розового лоскута перед нижними зубами, нет чёрных дырок под ноздрями, видны оба ряда зубов и язык.
Если замечен любой дефект — скорректируйте пороги/координаты в `face_config.json` (`lower_flap_thresh`, `cavity_z_max`, `eye_r/eye_l`) и перегоните Шаг 3 (занимает ~15 секунд) до 100% чистых рендеров.

### Шаг 5. Импорт в UE 5.9, бэкап, проверка масштаба скелета и подключение к плагину `IsrionFace`
1. **Перед перезаписью** существующего `USkeletalMesh` обязательно сохраните резервную копию исходного FBX и `.uasset.bak` в `Saved/IsrionFace/MeshBackups/<Имя>_YYYYMMDD_HHMMSS.*`.
2. **Масштаб Unreal (КРИТИЧНО!):** скрипты `inspect_face_grid.py` и `build_face_rig.py` сами переводят UE-сантиметры (`170 cm`) → метры (`1.70 m`) для точной хирургии и **обратно в нативные UE-сантиметры (`scale_length=0.01`, `arm.scale=(1,1,1)`, `apply_scale_options='FBX_SCALE_NONE'`)** при экспорте. Никогда не экспортируйте риг в метрах с `FBX_SCALE_ALL` — иначе кость `root` получит `scale=(100,100,100)`, и все приаттаченные сокеты (`HairSocket` и т.д.) вырастут в 100 раз!
3. Импортируйте готовый FBX в UE 5.9 с `import_morph_targets = True`, `update_skeleton_reference_pose = False`, `import_uniform_scale = 1.0`, указанием исходного `USkeleton` и сохранением `PhysicsAsset` / `ClothingAssets` / исходных слотов тела.
4. **Обязательная пост-проверка после импорта (Python в UE):**
   - Проверьте `get_socket_transform('root').scale3d` и `get_socket_transform('head').scale3d` — **ДОЛЖНО быть `(1.0, 1.0, 1.0)`** (если `~100.0` — немедленно исправьте экспорт в сантиметры!).
   - Проверьте, что у **всех** материалов на SKM (включая тело и глаза, не только `M_IsrionFace_*`) включён `used_with_morph_targets = True` (для `MaterialInstanceConstant` на базе `/InterchangeAssets/gltf/M_Default` перепривяжите parent на `/IsrionFace/Materials/M_IsrionFace_GltfMorphBase`).
5. Вызовите библиотеку плагина `IsrionFace` (или откройте панель `Tools -> Isrion Face` консольной командой `IsrionFace.OpenPanel <SKMPath>`):
   - Автоматически создайте персональные `MI_<Имя>_Eyelashes`, `MI_<Имя>_Teeth`, `MI_<Имя>_MouthInterior`, `MI_<Имя>_InnerLip`, `MI_<Имя>_Tongue` от мастер-материалов `/IsrionFace/Materials/*` и назначьте их на соответствующие слоты `USkeletalMesh`.
   - Создайте профиль лица `DA_<Имя>_FaceProfile` (`UIsrionFaceProfileAsset`).
6. Проверьте результат живым рендером `SceneCapture2D` (с адекватной экспозицией, без белого пересвета!) на кадре открытых глаз и кадре `eyeBlinkBoth=1.0, jawOpen=0.90`.
