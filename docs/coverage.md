# Проверка бронирования и покрытия кода

19 декабря 2026 года, Windows x64, Qt 5.15.2, GoogleTest 1.15.2.

В сборке Release с MSVC прошли 28 тестов. Из них 20 проверяют модель и файлы, 8 открывают окна Qt и проверяют действия оператора. При предыдущей проверке 13 декабря в Linux с GCC 13.3 и `BUILD_GUI=OFF` прошли все 19 тестов модели и файлов.

Для измерения покрытия те же 28 тестов выполнены в отдельной сборке с clang-cl 21.1.8 без оптимизации. Числитель показывает, сколько строк или исходов ветвления выполнилось хотя бы один раз. Знаменатель показывает их общее число по данным llvm-cov.

| Файл | Строки | Покрытие строк | Исходы ветвлений |
|---|---:|---:|---:|
| cinema.cpp | 350/365 | 95,89% | 182/232 |
| fare.cpp | 19/19 | 100,00% | 4/4 |
| booking_file.cpp | 128/128 | 100,00% | 51/58 |
| app.cpp | 179/184 | 97,28% | 59/76 |
| dialogs.cpp | 634/651 | 97,39% | 97/120 |
| **Всего** | **1310/1347** | **97,25%** | **393/490 (80,20%)** |

В подсчёт входят только перечисленные файлы. Тесты создают окно с собственным хранилищем. Запуск процесса в main.cpp, установка блокировки файла, заголовки, библиотеки Qt и GoogleTest, а также сгенерированный код в таблицу не входят.

## Как повторить

Использовались Developer PowerShell для VS 2022 x64, CMake, Ninja, LLVM с библиотекой профилирования и комплект Qt для MSVC. Укажите пути к установленным LLVM и Qt. Запускайте команды из корня проекта. Для повторного замера выберите пустой каталог профилей.

~~~powershell
$qt = 'C:/ProgramData/anaconda3/Library'
$env:Path = "$qt/bin;C:/Program Files/LLVM/bin;$env:Path"
$env:LIB = "C:/Program Files/LLVM/lib/clang/21/lib/windows;$env:LIB"
cmake -S . -B build-cov -G Ninja -DCMAKE_BUILD_TYPE=Release `
  -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl `
  "-DCMAKE_PREFIX_PATH=$qt" `
  "-DCMAKE_CXX_FLAGS_RELEASE=/Od /DNDEBUG /clang:-fprofile-instr-generate /clang:-fcoverage-mapping" `
  "-DCMAKE_EXE_LINKER_FLAGS=clang_rt.profile-x86_64.lib"
cmake --build build-cov --target cinema_tests cinema_gui_tests
$profilesDir = New-Item -ItemType Directory -Path "build-cov/run-$([guid]::NewGuid())"
$env:LLVM_PROFILE_FILE = "$($profilesDir.FullName)/test-%p.profraw"
ctest --test-dir build-cov -C Release --output-on-failure
$profiles = (Get-ChildItem $profilesDir.FullName -Filter '*.profraw').FullName
llvm-profdata merge -sparse $profiles -o build-cov/cinema.profdata
llvm-cov report build-cov/cinema_tests.exe -object build-cov/cinema_gui_tests.exe `
  '--instr-profile=build-cov/cinema.profdata' -sources src/cinema.cpp src/fare.cpp `
  src/booking_file.cpp src/app.cpp src/dialogs.cpp
~~~

Полный список сценариев выводится командой `ctest --test-dir build -C Release -N` после обычной сборки с тестами. Примеры проверок находятся в [тестах модели](../tests/cinema_tests.cpp) и [тестах окна](../tests/gui_tests.cpp).
