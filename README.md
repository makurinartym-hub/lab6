# Лабораторная работа №6. Аллокаторы

Макурин Артём Сергеевич, 8В51Т. C++20.

## Структура

- `include/Allocators.hpp` — ArenaResource, PoolResource, ArenaAllocator<T>, PoolAllocator<T>.
- `include/List.hpp`, `include/Vector.hpp` — контейнеры из предыдущих работ с поддержкой аллокаторов.
- `src/main.cpp` — бенчмарк.
- `tests/tests.cpp` — девять групп проверок (в том числе 12 сочетаний контейнеров и аллокаторов).
- `scripts/` — замеры и Valgrind Massif.
- `results/` — полученные локальные результаты.
- `.github/workflows/ci.yml` — Ubuntu + Windows, тесты, Massif, релиз по тегу.

## Сборка (Linux / Dev Container)

Открой папку lab6 в VS Code, затем **Dev Containers: Reopen in Container**.
В контейнере уже установлены CMake, Ninja, Valgrind, Python и matplotlib.

```bash
cmake --preset release
cmake --build --preset release
ctest --preset release
./build/release/lab6_tests
python3 scripts/benchmark.py build/release/lab6_benchmark
```

Без Dev Container установи зависимости Ubuntu / WSL:
```bash
sudo apt update
sudo apt install build-essential cmake ninja-build valgrind python3-matplotlib git
```

Пример запуска одной комбинации: `./build/release/lab6_benchmark List pool 100000 5`.
Параметры: контейнер, аллокатор, количество элементов, число циклов.
Вывод: контейнер, аллокатор, время (мс), пиковая RSS (КиБ), контрольная сумма.

### Проверка памяти

```bash
cmake --preset sanitizers
cmake --build --preset sanitizers
ctest --preset sanitizers
valgrind --leak-check=full --errors-for-leak-kinds=all --error-exitcode=1 ./build/release/lab6_tests
python3 scripts/massif.py build/release/lab6_benchmark
```

Massif формирует 12 сырых файлов .out, 12 текстовых графиков ms_print, 4 PNG
(по одному на контейнер с тремя кривыми) и peaks.csv в results/massif/.
Ось X — счётчик байтов выделения/освобождения Massif, не время в секундах.
RSS — пиковая резидентная память всего процесса, а Massif — память кучи с накладными расходами; показатели отличаются.

### Windows (Visual Studio Build Tools с C++)

В PowerShell из папки проекта:
```powershell
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
.\build\Release\lab6_tests.exe
python scripts/benchmark.py build/Release/lab6_benchmark.exe
```
Для Valgrind используй WSL или скачай результаты из GitHub Actions.

## Загрузка на GitHub

1. Создай пустой репозиторий lab6 в аккаунте makurinartym-hub (без README и лицензии).
2. Распакуй архив. Открой терминал именно в папке lab6, где CMakeLists.txt.
3. Выполни команды:
```bash
git init
git add .
git commit -m "Implement arena and pool allocators"
git branch -M main
git remote add origin https://github.com/makurinartym-hub/lab6.git
git push -u origin main
```
4. Открой вкладку Actions. Дождись зелёных заданий build для Ubuntu и Windows,
   а также massif. Скачай artifact lab6-memory-results. В отчёт вставь
   PNG из results/massif и скриншоты успешных сборок.
5. Если все задания прошли:
```bash
git tag v1.0.0
git push origin v1.0.0
```
6. Workflow автоматически соберёт два ZIP с бинарниками и создаст release v1.0.0
   после успешных тестов и профилирования. Проверь Releases и сделай скриншот.
   Если репозиторий уже существует, не перезаписывай его историю: клонируй,
   скопируй файлы и сделай обычный commit/push.

## Кратко о реализации

Arena выдаёт участки из чанка 64 КиБ, выравнивает std::align; для больших массивов
создаёт чанк достаточного размера. deallocate ничего не делает. reset освобождает
чанки; его разрешено вызывать только когда не осталось использующих память объектов.

Pool группирует фиксированные слоты по размеру запроса и выравниванию. Для каждого
класса размера свой FreeNode/free list. Для массива allocate(n) выбирается слот,
способный вместить n элементов подряд; слоты не склеиваются. Освобождённые слоты
можно повторно использовать. Чанки уничтожаются при завершении жизни ресурса.

Копии аллокаторов и rebind разделяют ресурс через shared_ptr, чтобы не освободить
память раньше времени. Сравнение аллокаторов сравнивает адреса ресурсов.
Контейнеры управляют временем жизни объектов через allocator_traits.
List использует rebind_alloc<Node>. Vector сохраняет Numeric из лабораторной 3,
при росте использует reserve и move_if_noexcept. При перемещении и обмене
контейнеров состояние аллокатора переносится вместе с памятью. Реализация
рассчитана на std::allocator и два разработанных аллокатора; не является полной
заменой стандартных контейнеров для всех сторонних аллокаторов.

Локальные результаты в results получены на Linux, GCC 14.2.0. По умолчанию
100 000 int, 5 циклов, 3 отдельных запуска: медиана времени, максимум пиков RSS.
Время включает создание, заполнение, обход, clear и уничтожение контейнеров
и ресурса, поэтому включает также накладные расходы контейнеров.

Локальная проверка выполнена непосредственно через g++: все 9 групп тестов
прошли, ASan/UBSan также прошли с ASAN_OPTIONS=detect_leaks=0 (LeakSanitizer
недоступен в среде). CMake и Valgrind здесь не установлены, поэтому их запуск и
сборка Windows должны быть подтверждены в Dev Container или GitHub Actions.
График benchmark.png показывает RSS, не Massif. Результаты Massif появятся
после запуска указанного скрипта или workflow.
