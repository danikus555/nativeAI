# NativeAI — Behaviour Specification v0.1
Дата: 2026-12-16. Статус: проект требований, не описание реализованного продукта.

## Цель
Один C++20 runtime (модульный монолит, Clean Architecture, HAL), лёгкий HTML/CSS/Vanilla JS UI для desktop, CLI/API для headless, IoT Edge и server; платформенные сборки macOS, Linux, Windows, Android. GGUF/llama.cpp — первоначальный inference backend, заменяемый через интерфейсы. ACC — независимая от модели политика адаптивного управления; глубокое управление зависит от возможностей адаптера. GPU, датчики и OS sandbox не считаются доступными без проверки. Не требуются Ollama, Python, JVM, Node.js или Docker для основного desktop runtime; Android может требовать системную Java/Kotlin оболочку.

## Как читать
Файлы features/*.feature используют стандартные английские ключевые слова Gherkin и русские названия/шаги. Уникальный тег @NA-XXX-NNN — идентификатор сценария; @P0 — MVP, @P1 — расширение, @P2 — последующие исследования. Это спецификация поведения и критерии приёмки, а не работающие тесты: step definitions, fixtures, mocks и интеграция с runner ещё не разработаны. Каждый сценарий исполняется с изолированной тестовой копией Workspace и подменяемыми датчиками, если не помечен как hardware test. Examples — тестовые данные, не измерения реального оборудования.

## Базовые правила
- Workspace задаётся пользователем (Desktop, Documents, другой локальный каталог или отдельный внешнего SSD); IN/MODELS и входные файлы доступны только для разрешённого чтения; результаты — OUT; временная обработка — WORKSPACE; LOGS и SETTINGS защищены от модели. Доступ к ОС и сети только через проверенные адаптеры и явно разрешённые инструменты.
- RAM/VRAM: по умолчанию резерв 25% физической ёмкости каждого независимого пула. Полный бюджет приложения включает веса, KV cache, runtime, промежуточные буферы и другие размещения приложения. Динамически учитывается доступная память; у unified memory единый бюджет, без суммирования VRAM и RAM. Резерв 25% — цель политики, не гарантия свободной памяти ОС, которой управляет ОС; при внешней нагрузке новые выделения блокируются, приложения адаптируются или останавливаются. Настройки изменяет только пользователь в пределах безопасной политики.
- ACC: soft real-time; отдельный управляющий контур. +5 и −10 процентных пунктов вычислительного бюджета — стартовая политика, не изменение напряжения, физической мощности или частот; только поддерживаемые механизмы scheduling. Начальные интервалы: watchdog 100 ms, telemetry 500 ms, thermal 1 s, оценка и корректировка 3 s, прогноз 5 s; все являются предлагаемыми параметрами тестовой конфигурации, не гарантиями deadlines. Температурные пороги — профиль оборудования, а не универсальная температура. Приоритет: аппаратная безопасность и security > отзывчивость > качество > производительность.
- Разрешения: default deny, все AI tool requests проверяются независимо от текста модели; исходные данные неизменны. Fail closed для привилегированных действий при отказе governance. Если нет проверенной изоляции процесса, запуск внешнего кода отключён. В Edge-режиме модель только предлагает разрешённые команды; управление критическими физическими процессами вне scope. Никаких обещаний hard real-time или сертификации.
- CPU fallback допустим лишь при корректном backend и достаточном ресурсе; иначе остановка. Модель/квантование/контекст не меняются незаметно. Расчёт времени — диапазон, не точное обещание; предобработка и decode измеряются отдельно.
- Начальные параметры для тестов: один inference request, отсутствие облака/телеметрии, read-only IN, отсутствие shell/network по умолчанию. Сборка и тестирование проектов — явный opt-in, allowlist и OS sandbox.
- Профили: Desktop, Server, Edge Lite, Mobile; одна кодовая база, отдельные сборки по ABI/OS. Legacy hardware поддерживается по проверенным capability, не по году выпуска.

## Standards & Methodologies (п. 9)
Tailoring, не сертификация: сопоставление концептуальное, без заявления соответствия конкретным пунктам; точные применимые требования и редакции утверждаются перед реализацией.
| Референс | Применение | Сценарии |
|---|---|---|
| NASA-STD-8739.8B | assurance, safety, IV&V | SAF, VER, OPS |
| MIL-STD-882E Change 1 | hazard management, risk reduction | SAF, ACC, VER |
| DoD MOSA | открытые интерфейсы, заменяемость | PLT, MDL |
| NASA NPR 7150.2D | жизненный цикл, traceability | VER, OPS |
| NASA-STD-7009B | достоверность экспериментальных моделей/симуляций | ACC, VER |
| RTCA DO-178C, ISO 26262, IEC 61508 | принципы функциональной безопасности, без claims | SAF, VER |
| IEC 62443, ISO/IEC 27001 | изоляция, security risk management | GOV, NET |
| ISO/IEC 12207, ISO/IEC/IEEE 15288, 42010, ISO/IEC 25010 | lifecycle, systems engineering, архитектура, качество | PLT, VER |
| ISO/IEC 42001, NIST AI RMF, NIST AI 600-1 | AI governance и риск | GOV, MDL, VER |
| OWASP LLM/Agentic Security, MITRE ATLAS, STRIDE, Zero Trust | threat modelling, least privilege | GOV, NET |
| CERT C++, MISRA C++ | defensive coding, review и анализ | VER, SAF |

Публичные первичные документы, использованные при формировании подхода:
- https://standards.nasa.gov/standard/nasa/nasa-std-87398
- https://www.cto.mil/wp-content/uploads/2025/07/MIL-STD-882E-w_CHANGE-1.pdf
- https://www.cto.mil/sea/mosa/
- https://nodis3.gsfc.nasa.gov/displayDir.cfm?Internal_ID=N_PR_7150_002D_
- https://standards.nasa.gov/standard/nasa/nasa-std-7009
- https://www.rtca.org/do-178/
- https://www.iso.org/standard/42001
- https://www.iso.org/standard/27001
- https://nvlpubs.nist.gov/nistpubs/ai/NIST.AI.600-1.pdf
- https://genai.owasp.org/llmrisk/llm062025-excessive-agency/

## Engineering Philosophy (п. 10)
Software Engineering, Embedded Systems Engineering, Computer Engineering, Control Systems Engineering, Soft Real-Time Systems, AI, Cybersecurity, AI Governance, Systems Engineering, Reliability Engineering, Safety Engineering, Verification & Validation. Hardware-first, safety/security-first, minimal dependencies, least privilege, offline-first, predictive control, graceful degradation, no vendor lock-in, long-term compatibility. Нет разгона, изменения напряжения, отключения штатных защит.
PBIT — проверка запуска, CBIT — контроль в работе, IBIT — диагностика по запросу. FMEA/FTA/Hazard Register и независимая верификация используются как процессы инженерного обеспечения; не объявляются завершёнными до получения доказательств.

## Этапы
P0: native runtime, first start, GGUF CPU, UI/CLI, file routing, memory budget, conservative controller, sandbox policy, diagnostics.
P1: GPU/hybrid validation, predictive tuning, REST, project agent, approved sandboxed build, edge/Mobile.
P2: дополнительные форматы, operator-level optimization, MPC, распределённые вычисления (отдельное решение).

## Inventory and validation
12 feature files; 112 scenario definitions (includes 1 outline with 5 examples = 116 cases); priorities {'P0': 80, 'P1': 30, 'P2': 2}.

| Feature | Scenarios |
|---|---:|
| 01_plt.feature | 7 |
| 02_ini.feature | 8 |
| 03_mdl.feature | 11 |
| 04_res.feature | 10 |
| 05_acc.feature | 10 |
| 06_saf.feature | 11 |
| 07_gov.feature | 14 |
| 08_net.feature | 7 |
| 09_prj.feature | 9 |
| 10_edg.feature | 8 |
| 11_ops.feature | 7 |
| 12_ver.feature | 10 |

Проверены уникальность идентификаторов, структура Given/When/Then, количество сценариев и арифметика примеров. Полный Gherkin parser и step definitions не запускались; аппаратные тесты не выполнялись.
