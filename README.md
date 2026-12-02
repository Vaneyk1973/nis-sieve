# nis-sieve

Проект команды 12 по НИС «Распределённые системы 2». Пишем свои SIEVE, LRU и ARC в общем симуляторе кэша и сравниваем их по доле промахов и служебным операциям на открытых трейсах.

[Задание P05](https://distsys.ru/osukhoroslov/nis2/src/branch/main/project-tasks/p05-sieve.md)

Участники: Смирнов Глеб, Смирнягин Артём, Хмура Иван.

## Что где лежит

- [nis/project.md](nis/project.md): что делаем и какие приняли упрощения
- [nis/experiment-plan.md](nis/experiment-plan.md): план эксперимента
- [nis/checkpoints/01.md](nis/checkpoints/01.md): отчёт по КТ1
- [nis/checkpoints/02.md](nis/checkpoints/02.md): отчёт по КТ2 и результаты прогона SIEVE
- [nis/checkpoints/01-results](nis/checkpoints/01-results): сохранённые результаты проверок
- [src](src): симулятор `nis-sieve`, драйверы трейсов и реализации SIEVE, LRU и ARC
- [tests](tests): модульные тесты, сценарии сверок и маленькие входы
- [prototypes/arc](prototypes/arc): отдельный прототип ARC для экспериментов КТ1

Реализованы SIEVE, LRU и ARC на общем интерфейсе. Один исполняемый файл поддерживает все три политики.

## Запуск

### Локальная сборка

Нужны компилятор с поддержкой `-std=c++26`, Meson, Ninja и Python 3 (в Nix: `nix-shell`). Команды запускаются из корня репозитория.

```sh
meson setup build
meson compile -C build
meson test -C build --print-errorlogs
./build/src/nis-sieve text sieve tests/data/basic.txt 2
```

`meson test` запускает модульный тест ARC и короткие прогоны всех трёх политик на текстовых и бинарных входах. Docker, `cachesim` и сеть для этих тестов не нужны; сохранённые результаты в `nis/checkpoints/` не меняются.

Синтаксис симулятора: `nis-sieve text POLICY TRACE CAPACITY` и `nis-sieve binary POLICY TRACE CAPACITY...`. В режиме `text` CSV содержит строку на запрос, в `binary` — строку со сводными счётчиками на каждый размер кэша. `POLICY` — `sieve`, `lru` или `arc`.

### Docker для сверок с эталоном

При первой сборке образа нужна сеть.

```sh
docker build -t nis-sieve:dev .
```

В образе GCC 16.2.0, Meson 1.12.1, Ninja, CMake, Python 3 и `cachesim` из артефакта статьи (коммит `0861f8261c37b8286a70449a1defb5a4749c72d2`). В `cachesim` мы добавили только вывод целых счётчиков запросов и промахов (строка `EXACT`), политики не меняли. Штатно он показывает долю с четырьмя знаками после запятой, для точной сверки этого мало.

Шелл для работы с кодом:

```sh
docker run --rm -it --user "$(id -u):$(id -g)" \
  --mount "type=bind,src=$PWD,dst=/workspace" nis-sieve:dev
```

## Проверки

### Сквозной прогон КТ2

Проверка читает короткий трейс, запускает политику, сохраняет счётчики по запросам и сверяет число запросов и промахов с `libCacheSim`. `basic.txt` при размере кэша 2 дополнительно сверяется с [журналом операций](tests/data/basic-operations.csv), включая ID вытесненных объектов. `order.txt` при размере кэша 3 проверяет случай, где LRU и SIEVE дают разные результаты. Оба прогона однопоточные, без прогрева, размер кэша задан числом объектов.

В Docker-оболочке из раздела [«Запуск»](#запуск):

```sh
meson setup build/kt2-reference -Dreference_tests=true -Dbuildtype=debugoptimized \
  -Db_sanitize=address,undefined -Dcpp_link_args=-no-pie
meson test -C build/kt2-reference --print-errorlogs kt2-reference-sieve
```

Для LRU и ARC запустите `kt2-reference-lru` и `kt2-reference-arc`. Чтобы проверить все три политики, укажите `--suite kt2-reference` вместо имени теста. Новые результаты сохраняются в `build/kt2-reference/tests/kt2-results/<policy>/`. В `*-requests.csv` записываются счётчики на каждый запрос, в `*-reference.log` вывод эталона, в `summary.csv` сводка успешного прогона. [Результаты КТ2](nis/checkpoints/02-results) остаются неизменными. Идентификаторы вытесненных объектов восстанавливаются независимыми повторами коротких префиксов без изменения счётчиков основного запуска. Драйвер принимает до 64 запросов.

### Политики симулятора на больших трейсах

Прогоняет политику из `src/` на первых 10 млн запросов `meta_reag`, `cluster10` и `wiki_2019t` при тех же шести размерах кэша, что и в [проверке трёх трейсов](#три-больших-трейса), и сверяет число промахов с сохранёнными запусками `cachesim` из [large-traces](nis/checkpoints/01-results/large-traces). Нужны файлы в `data/`, их скачивает `check_large_traces.py`. Сеть не нужна.

```sh
meson setup build/kt2-large -Dlarge_trace_tests=true -Dbuildtype=release
meson test -C build/kt2-large --print-errorlogs kt2-large-arc
```

Результаты со всеми счётчиками пишутся в `build/kt2-large/tests/kt2-large-results/arc/results.csv`. Для LRU и SIEVE запустите `kt2-large-lru` и `kt2-large-sieve`, для всех трёх — `--suite kt2-large`.

### Быстрая

В Docker-оболочке, без сети:

```sh
meson setup build/sanitized -Dbuildtype=debugoptimized \
  -Db_sanitize=address,undefined -Dcpp_link_args=-no-pie
meson test -C build/sanitized --print-errorlogs
meson compile -C build/sanitized check-environment
```

Первая проверка запускает автономные тесты симулятора под ASan и UBSan. Цель `check-environment` дополнительно проверяет версии в образе, запускает `cachesim` на входах с известным ответом, тестирует прототип ARC и проверяет обработку плохих входов и загрузку начала трейса.

### Настоящий трейс

Скачивает `meta_reag` (334 МБ), берёт первые 5 млн запросов и сравнивает прототип ARC с версией ARC из `cachesim`. При расхождении падает. Нужно около 1,5 ГБ на диске и 1 ГБ памяти.

```sh
docker run --rm --memory 1g --memory-swap 1g --user "$(id -u):$(id -g)" \
  --mount "type=bind,src=$PWD,dst=/workspace" \
  nis-sieve:dev bash tests/check_real_trace.sh
```

### Три больших трейса

Первые 10 млн запросов `meta_reag`, `cluster10` и `wiki_2019t`, шесть размеров кэша: от 0,1% до 30% числа разных объектов в трейсе. Запускаем наш ARC и FIFO, LRU, SIEVE, ARC из `cachesim`: 90 запусков и 18 точных сверок ARC. Прогрева нет, основную серию это не заменяет.

При первом запуске нужна сеть. Скачивается только начало архивов, длина и SHA-256 проверяются. Входы лежат в `data/` и в git не попадают, это примерно 1 ГБ. Потом можно запускать с `--network none`. В конце печатает `ALL LARGE TRACE CHECKS PASSED: 18 exact ARC comparisons`.

```sh
docker run --rm --cpus 2 --memory 3g --memory-swap 3g --user "$(id -u):$(id -g)" \
  --mount "type=bind,src=$PWD,dst=/workspace" \
  nis-sieve:dev python3 tests/check_large_traces.py
```

Результаты пишутся в [large-traces](nis/checkpoints/01-results/large-traces).

### Выбор KV-трейса

Основные KV-трейсы у нас `cluster50`, `cluster53` и `cluster3`. Сначала был `cluster10`, но на нём почти все промахи это первые обращения к объектам, а их не избежать ни при какой политике, поэтому сравнивать там нечего. Эти три это все трейсы из обзора, где политики различаются на всех проверенных размерах кэша и есть сверка с эталоном. Сценарий сравнивает эти и другие KV-трейсы. Нужна сеть, файлы удаляются после анализа. Результаты пишутся в [kv-survey](nis/checkpoints/01-results/kv-survey).

```sh
docker run --rm --cpus 2 --memory 900m --memory-swap 900m --user "$(id -u):$(id -g)" \
  --mount "type=bind,src=$PWD,dst=/workspace" \
  nis-sieve:dev python3 -u tests/survey_kv_traces.py
```

### Замеры основных трейсов

Читает начало пяти основных трейсов и считает размеры объектов, записи с размером 0 и момент заполнения кэша. Нужна сеть, файлы не сохраняются. Результаты пишутся в [trace-stats](nis/checkpoints/01-results/trace-stats).

```sh
docker run --rm --cpus 2 --memory 1g --memory-swap 1g --user "$(id -u):$(id -g)" \
  --mount "type=bind,src=$PWD,dst=/workspace" \
  nis-sieve:dev python3 -u tests/trace_stats.py
```

### Синтетические сценарии

Сеть не нужна. 12 профилей с фиксированным seed (сканирование, циклы, смена горячего набора и так далее) и 9 размеров кэша, всего 108 точных сверок ARC под ASan и UBSan. Результаты пишутся в [scenarios](nis/checkpoints/01-results/scenarios).

```sh
docker run --rm --network none --cpus 2 --memory 2g --user "$(id -u):$(id -g)" \
  --mount "type=bind,src=$PWD,dst=/workspace" \
  nis-sieve:dev python3 tests/check_scenarios.py
```

## Описание применения генеративной модели

При работе над проектом использовался **Codex от OpenAI** для подготовки и оформления документации, помощи в отладке и проведения код-ревью. Инструмент применялся для структурирования описания проекта и плана экспериментов, поиска причин ошибок и анализа изменений в коде.

- Модель и источник: `gpt-6.1-sol`, разработчик и поставщик [OpenAI](https://openai.com/); доступ через приложение Codex.
- Части материалов и способ применения: участники команды готовили черновики отдельных фрагментов README, [описания проекта](nis/project.md), [плана эксперимента](nis/experiment-plan.md) и [отчёта КТ1](nis/checkpoints/01.md). Codex использовался для их редактуры, после чего участники команды выполняли постредактуру. Для отладки и код-ревью модели передавались сообщения об ошибках и изменения кода для анализа причин и предложений по исправлению.
- Оценка эффективности: применение модели помогло структурировать документацию, уточнить формулировки и выявить ошибки в обработке входных данных и процедурах проверки.

Ответственность за корректность кода, достоверность результатов и понимание работы несёт команда. Раздел оформлен согласно [правилам использования ИИ студентами НИУ ВШЭ](https://www.hse.ru/studyspravka/ai_guidelines/) и [требованиям НИС](https://distsys.ru/osukhoroslov/nis2/src/branch/main/llm.md).
