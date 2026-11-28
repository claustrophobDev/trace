# Сторонние компоненты

Trace динамически подключает Qt Core, GUI, Quick, Quick Controls, Network, SQL и WebSockets. Qt Test используется только для тестов. У модулей Qt есть условия LGPL/GPL и коммерческого лицензирования. [Лицензирование Qt](https://doc.qt.io/qt-6/licensing.html)

В CI используется Qt 6.8.3. Тексты LGPL и GPL для поставки находятся в [notices/Qt](notices/Qt/). [Исходники Qt 6.8.3](https://download.qt.io/archive/qt/6.8/6.8.3/single/)

SQLite используется через плагин QSQLITE. [Лицензирование SQLite](https://www.sqlite.org/copyright.html)

CMake, Ninja и aqtinstall используются при сборке. Лицензия исходного кода Trace будет выбрана после отдельного аудита.
