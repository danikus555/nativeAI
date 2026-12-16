@NET @nativeai
Feature: Сетевая безопасность и приватность
  Контракт целевого поведения NativeAI.

  @NA-NET-001 @P0
  Scenario: Offline по умолчанию
    Given создан новый Workspace
    When модель запрашивает внешний сетевой доступ
    Then внешнее соединение блокируется

  @NA-NET-002 @P0
  Scenario: Запрет локальной сети
    Given LAN access disabled
    When модель запрашивает обращение к соседнему устройству
    Then сетевой доступ запрещается

  @NA-NET-003 @P0
  Scenario: Нет телеметрии без согласия
    Given telemetry disabled
    When задача завершается
    Then статистика остаётся в локальных LOGS и не передаётся наружу

  @NA-NET-004 @P1
  Scenario: Ограниченный MQTT endpoint
    Given оператор разрешил конкретный broker и topic
    When Edge adapter публикует событие
    Then доступ разрешён только утверждённому endpoint и topic

  @NA-NET-005 @P1
  Scenario: Запрет обхода egress
    Given разрешённый downloader получил перенаправление на запрещённый endpoint
    When он пытается продолжить загрузку
    Then перенаправление блокируется и временные данные не импортируются

  @NA-NET-006 @P1
  Scenario: Недоступна проверенная сетевая изоляция
    Given платформа не позволяет подтвердить запрет egress у внешнего executor
    When оператор запускает агент с сетевым запретом
    Then запуск executor блокируется вместо необоснованного обещания offline

  @NA-NET-007 @P1
  Scenario: Локальный API
    Given Server mode слушает loopback по умолчанию
    When запрос поступает с внешнего интерфейса
    Then соединение не обслуживается без явной настройки и авторизации

