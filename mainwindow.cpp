#include "mainwindow.h"
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QGraphicsItem>
#include <QGraphicsSimpleTextItem>
#include <QPushButton>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QComboBox>
#include <QSpinBox>
#include <QTableView>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QMessageBox>
#include <QPolygonF>
#include <QRandomGenerator>
#include <QtMath>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlError>
#include <QSqlTableModel>
#include <QStringList>
#include <QStyledItemDelegate>
#include <QApplication>
#include <QStyle>
#include <QPainter>
#include <QDebug>

// Названия типов фигур (так они хранятся в базе данных и показываются в таблице)
static const QString TYPE_RECT    = QStringLiteral("прямоугольник");
static const QString TYPE_ELLIPSE = QStringLiteral("эллипс");
static const QString TYPE_POLY    = QStringLiteral("многоугольник");

// ======================================================================
// Делегат: рисует 1, 2 или 3 фигуры в ячейке в зависимости от
// количества элементов данного типа
// ======================================================================
class CountDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    // Qt вызывает этот метод для отрисовки каждой ячейки столбца
    void paint(QPainter *p, const QStyleOptionViewItem &opt,
               const QModelIndex &index) const override
    {
        // Рисуем фон ячейки (выделение и т.д.) без текста
        QStyleOptionViewItem o = opt;
        initStyleOption(&o, index);
        o.text.clear();
        QStyle *style = o.widget ? o.widget->style() : QApplication::style();
        style->drawControl(QStyle::CE_ItemViewItem, &o, p, o.widget);

        // Сколько фигур нужно нарисовать (правила из задания)
        int count = index.data().toInt();
        int n = 0;
        if (count > 10)       n = 3;   // больше 10   -> 3 фигуры
        else if (count >= 4)  n = 2;   // от 4 до 10  -> 2 фигуры
        else if (count >= 1)  n = 1;   // от 1 до 3   -> 1 фигура
        if (n == 0)
            return;

        // Тип фигуры берём из столбца 1 (Тип) той же строки
        QString type = index.siblingAtColumn(1).data().toString();

        // Размеры и положение рисунков внутри ячейки
        int h = opt.rect.height() - 10;
        int w = int(h * 1.4);
        int gap = 6;
        int x = opt.rect.left() + 8;
        int y = opt.rect.top() + 5;

        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->setPen(Qt::black);

        // Рисуем n фигур подряд, слева направо
        for (int i = 0; i < n; ++i) {
            QRect r(x + i * (w + gap), y, w, h);

            if (type == TYPE_RECT) {
                p->setBrush(QColor("#a8d8ff"));
                p->drawRect(r);
            } else if (type == TYPE_ELLIPSE) {
                p->setBrush(QColor("#ffd8a8"));
                p->drawEllipse(r);
            } else {   // многоугольник: рисуем треугольник
                p->setBrush(QColor("#b8f0b8"));
                QPolygon tri;
                tri << QPoint(r.center().x(), r.top())
                    << QPoint(r.right(), r.bottom())
                    << QPoint(r.left(), r.bottom());
                p->drawPolygon(tri);
            }
        }
        p->restore();
    }

    // Рекомендуемый размер ячейки
    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override
    {
        return QSize(110, 36);
    }
};

// ======================================================================
// Главное окно
// ======================================================================
MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setWindowTitle("Лабораторная работа: сцена Qt и база данных SQLite");

    // База данных должна существовать до создания модели
    initDb();

    // Графическая сцена (холст) и виджет для её отображения
    m_scene = new QGraphicsScene(this);
    m_scene->setSceneRect(0, 0, 500, 400);
    auto *view = new QGraphicsView(m_scene);

    // ----- Модель и таблица -----
    // QSqlTableModel читает таблицу shapes, QTableView её показывает
    m_model = new QSqlTableModel(this);
    m_model->setTable("shapes");
    m_model->setHeaderData(0, Qt::Horizontal, "№");
    m_model->setHeaderData(1, Qt::Horizontal, "Тип");
    m_model->setHeaderData(2, Qt::Horizontal, "Связи");
    m_model->setHeaderData(4, Qt::Horizontal, "Всего");
    m_model->select();

    m_table = new QTableView;
    m_table->setModel(m_model);
    m_table->hideColumn(3);   // скрываем служебный столбец hidden
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);  // только чтение
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->setMinimumWidth(320);

    // Подключаем делегат к столбцу "Всего" (номер 4)
    m_table->setItemDelegateForColumn(4, new CountDelegate(m_table));
    m_table->verticalHeader()->setDefaultSectionSize(36);

    // Клик по строке таблицы -> выделяется соответствующая фигура на сцене
    connect(m_table->selectionModel(), &QItemSelectionModel::currentRowChanged, this,
            [this](const QModelIndex &cur, const QModelIndex &) {
                if (!cur.isValid()) return;
                int id = m_model->data(m_model->index(cur.row(), 0)).toInt();
                QGraphicsItem *item = m_items.value(id, nullptr);
                if (!item) return;
                m_scene->clearSelection();
                item->setSelected(true);
            });

    // ----- Фильтры -----
    m_editNum = new QLineEdit;
    m_editNum->setPlaceholderText("все");

    m_comboType = new QComboBox;
    m_comboType->addItems({"Все", TYPE_RECT, TYPE_ELLIPSE, TYPE_POLY});

    m_spinCount = new QSpinBox;
    m_spinCount->setRange(0, 999);
    m_spinCount->setSpecialValueText("все");   // значение 0 показывается как "все"

    auto *form = new QFormLayout;
    form->addRow("Номер:", m_editNum);
    form->addRow("Тип:", m_comboType);
    form->addRow("Всего =", m_spinCount);

    // Любое изменение фильтра сразу обновляет таблицу
    connect(m_editNum,   &QLineEdit::textChanged, this, &MainWindow::applyFilter);
    connect(m_comboType, &QComboBox::currentTextChanged, this, &MainWindow::applyFilter);
    connect(m_spinCount, QOverload<int>::of(&QSpinBox::valueChanged),
            this, &MainWindow::applyFilter);

    // ----- Размеры фигур -----
    auto *spinW = new QSpinBox;
    spinW->setRange(20, 200);
    spinW->setValue(60);

    auto *spinH = new QSpinBox;
    spinH->setRange(20, 200);
    spinH->setValue(40);

    auto *spinSides = new QSpinBox;   // число сторон многоугольника
    spinSides->setRange(3, 8);
    spinSides->setValue(3);

    auto *dims = new QHBoxLayout;
    dims->addWidget(new QLabel("Ширина:"));
    dims->addWidget(spinW);
    dims->addWidget(new QLabel("Высота:"));
    dims->addWidget(spinH);
    dims->addWidget(new QLabel("Сторон (многоугольник):"));
    dims->addWidget(spinSides);

    // ----- Кнопки -----
    auto *btnRect    = new QPushButton("Прямоугольник");
    auto *btnEllipse = new QPushButton("Эллипс");
    auto *btnPoly    = new QPushButton("Многоугольник");
    auto *btnLink    = new QPushButton("Связать");
    auto *btnDelete  = new QPushButton("Удалить выбранную фигуру");

    auto *buttons = new QHBoxLayout;
    buttons->addWidget(btnRect);
    buttons->addWidget(btnEllipse);
    buttons->addWidget(btnPoly);
    buttons->addWidget(btnLink);

    // Левая колонка: сцена, размеры, кнопки
    auto *left = new QVBoxLayout;
    left->addWidget(view);
    left->addLayout(dims);
    left->addLayout(buttons);

    // Правая колонка: фильтры, таблица, кнопка удаления
    auto *right = new QVBoxLayout;
    right->addLayout(form);
    right->addWidget(m_table);
    right->addWidget(btnDelete);

    auto *layout = new QHBoxLayout;
    layout->addLayout(left, 3);
    layout->addLayout(right, 2);

    auto *central = new QWidget;
    central->setLayout(layout);
    setCentralWidget(central);
    resize(1100, 600);

    // ----- Создание фигур по нажатию кнопок -----
    connect(btnRect, &QPushButton::clicked, this, [this, spinW, spinH]() {
        addShape(m_scene->addRect(0, 0, spinW->value(), spinH->value(),
                                  QPen(Qt::black), QBrush(QColor("#a8d8ff"))),
                 TYPE_RECT);
    });

    connect(btnEllipse, &QPushButton::clicked, this, [this, spinW, spinH]() {
        addShape(m_scene->addEllipse(0, 0, spinW->value(), spinH->value(),
                                     QPen(Qt::black), QBrush(QColor("#ffd8a8"))),
                 TYPE_ELLIPSE);
    });

    connect(btnPoly, &QPushButton::clicked, this, [this, spinW, spinH, spinSides]() {
        int n = spinSides->value();
        double w = spinW->value();
        double h = spinH->value();

        // n вершин равномерно расположены на эллипсе, вписанном в w x h
        QPolygonF poly;
        for (int i = 0; i < n; ++i) {
            double a = qDegreesToRadians(360.0 * i / n - 90);
            poly << QPointF(w / 2 + (w / 2) * qCos(a),
                            h / 2 + (h / 2) * qSin(a));
        }
        addShape(m_scene->addPolygon(poly, QPen(Qt::black),
                                     QBrush(QColor("#b8f0b8"))),
                 TYPE_POLY);
    });

    connect(btnLink,   &QPushButton::clicked, this, &MainWindow::linkSelected);
    connect(btnDelete, &QPushButton::clicked, this, &MainWindow::deleteSelected);

    // При любом изменении сцены (например, перемещении фигуры)
    // линии связей перерисовываются
    connect(m_scene, &QGraphicsScene::changed, this, &MainWindow::updateLinks);
}

MainWindow::~MainWindow()
{
}

// ======================================================================
// База данных (SQLite)
// ======================================================================
bool MainWindow::initDb()
{
    QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE");
    db.setDatabaseName("shapes.db");
    if (!db.open()) {
        QMessageBox::critical(nullptr, "Ошибка", db.lastError().text());
        return false;
    }

    // Пока при каждом запуске таблица создаётся заново
    QSqlQuery q;
    q.exec("DROP TABLE IF EXISTS shapes");
    q.exec("CREATE TABLE shapes ("
           "id INTEGER PRIMARY KEY AUTOINCREMENT,"   // идентификатор фигуры
           "type TEXT NOT NULL,"                     // тип фигуры
           "links TEXT DEFAULT '',"                  // id связанных фигур
           "hidden INTEGER DEFAULT 0,"               // служебный столбец
           "total INTEGER DEFAULT 0)");              // количество фигур этого типа
    return true;
}

// Добавляет фигуру в базу и возвращает её id
int MainWindow::insertShape(const QString &type)
{
    QSqlQuery q;
    q.prepare("INSERT INTO shapes (type) VALUES (?)");
    q.addBindValue(type);
    if (!q.exec()) {
        qDebug() << "Ошибка INSERT:" << q.lastError().text();
        return -1;
    }
    return q.lastInsertId().toInt();   // id, присвоенный базой данных
}

// Записывает в базу список id фигур, связанных с данной фигурой
void MainWindow::saveLinks(QGraphicsItem *item)
{
    QStringList ids;
    for (const Link &l : m_links) {
        if (l.a == item)
            ids << QString::number(l.b->data(0).toInt());
        else if (l.b == item)
            ids << QString::number(l.a->data(0).toInt());
    }

    QSqlQuery q;
    q.prepare("UPDATE shapes SET links = ? WHERE id = ?");
    q.addBindValue(ids.join(","));
    q.addBindValue(item->data(0).toInt());
    q.exec();
}

// Для каждой строки: total = количество фигур того же типа
void MainWindow::updateCounts()
{
    QSqlQuery q;
    q.exec("UPDATE shapes SET total = "
           "(SELECT COUNT(*) FROM shapes s2 WHERE s2.type = shapes.type)");
}

// ======================================================================
// Фильтры (меняют только отображение, из базы ничего не удаляется)
// ======================================================================
void MainWindow::applyFilter()
{
    QStringList cond;

    // Фильтр по номеру фигуры
    bool ok = false;
    int num = m_editNum->text().trimmed().toInt(&ok);
    if (ok)
        cond << QString("id = %1").arg(num);

    // Фильтр по типу фигуры
    if (m_comboType->currentIndex() > 0)
        cond << QString("type = '%1'").arg(m_comboType->currentText());

    // Фильтр по количеству фигур
    if (m_spinCount->value() > 0)
        cond << QString("total = %1").arg(m_spinCount->value());

    // Пустая строка означает отсутствие фильтра
    m_model->setFilter(cond.join(" AND "));
    m_model->select();
}

// ======================================================================
// Сцена
// ======================================================================
void MainWindow::addShape(QGraphicsItem *item, const QString &type)
{
    // Сохраняем фигуру в базе и получаем её идентификатор
    int id = insertShape(type);
    item->setData(0, id);        // "приклеиваем" id к фигуре
    m_items.insert(id, item);

    // Фигуру можно двигать и выделять мышью
    item->setFlag(QGraphicsItem::ItemIsMovable);
    item->setFlag(QGraphicsItem::ItemIsSelectable);
    item->setPos(QRandomGenerator::global()->bounded(400),
                 QRandomGenerator::global()->bounded(300));

    // Номер фигуры отображается в её центре
    auto *label = new QGraphicsSimpleTextItem(QString::number(id), item);
    label->setPos(item->boundingRect().center() - label->boundingRect().center());

    updateCounts();
    m_model->select();   // обновляем таблицу
}

// Соединяет линией две выделенные фигуры
void MainWindow::linkSelected()
{
    QList<QGraphicsItem *> sel = m_scene->selectedItems();
    if (sel.size() != 2) {
        QMessageBox::warning(this, "Связать",
                             "Выберите ровно 2 фигуры (щёлкните по первой, затем Ctrl+щелчок по второй).");
        return;
    }

    // Не создаём одну и ту же связь дважды
    for (const Link &l : m_links) {
        if ((l.a == sel[0] && l.b == sel[1]) || (l.a == sel[1] && l.b == sel[0]))
            return;
    }

    auto *line = m_scene->addLine(QLineF(), QPen(Qt::darkBlue, 2));
    line->setZValue(-1);   // линия рисуется позади фигур
    m_links.append({sel[0], sel[1], line});
    updateLinks();

    // Записываем связи в базу данных
    saveLinks(sel[0]);
    saveLinks(sel[1]);
    m_model->select();
}

// Перерисовывает все линии между центрами связанных фигур
void MainWindow::updateLinks()
{
    for (const Link &l : m_links) {
        l.line->setLine(QLineF(l.a->sceneBoundingRect().center(),
                               l.b->sceneBoundingRect().center()));
    }
}

// ======================================================================
// Удаление
// ======================================================================
void MainWindow::deleteSelected()
{
    // Сначала запоминаем id (сами фигуры скоро исчезнут)
    QList<int> ids;
    for (QGraphicsItem *it : m_scene->selectedItems())
        ids << it->data(0).toInt();

    if (ids.isEmpty()) {
        QMessageBox::information(this, "Удалить",
                                 "Сначала выберите фигуру (на сцене или в таблице).");
        return;
    }

    for (int id : ids)
        deleteShape(id);

    updateCounts();
    m_model->select();
}

// Удаляет фигуру со сцены и из базы вместе со всеми её связями
void MainWindow::deleteShape(int id)
{
    QGraphicsItem *item = m_items.value(id, nullptr);
    if (!item)
        return;

    // 1) Удаляем все линии (связи) этой фигуры
    QList<QGraphicsItem *> neighbors;
    for (int i = m_links.size() - 1; i >= 0; --i) {
        Link l = m_links[i];
        if (l.a == item || l.b == item) {
            neighbors << (l.a == item ? l.b : l.a);
            m_scene->removeItem(l.line);
            delete l.line;
            m_links.removeAt(i);
        }
    }

    // 2) Удаляем фигуру со сцены
    m_scene->removeItem(item);
    delete item;
    m_items.remove(id);

    // 3) Удаляем строку из базы данных
    QSqlQuery q;
    q.prepare("DELETE FROM shapes WHERE id = ?");
    q.addBindValue(id);
    q.exec();

    // 4) Обновляем столбец "Связи" у фигур, которые были связаны с удалённой
    for (QGraphicsItem *n : neighbors)
        saveLinks(n);
}