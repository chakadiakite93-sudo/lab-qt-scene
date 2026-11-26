#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QList>
#include <QMap>

class QGraphicsScene;
class QGraphicsItem;
class QGraphicsLineItem;
class QSqlTableModel;
class QTableView;
class QLineEdit;
class QComboBox;
class QSpinBox;

// Связь = две фигуры + линия, которая их соединяет
struct Link {
    QGraphicsItem *a;
    QGraphicsItem *b;
    QGraphicsLineItem *line;
};

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

private:
    // Работа со сценой
    void addShape(QGraphicsItem *item, const QString &type);  // добавить фигуру
    void linkSelected();               // соединить две выделенные фигуры
    void updateLinks();                // перерисовать линии связей
    void deleteSelected();             // удалить выделенные фигуры
    void deleteShape(int id);          // удалить фигуру и её связи
    void applyFilter();                // применить фильтры к таблице

    // Работа с базой данных
    bool initDb();                             // создать базу и таблицу
    int  insertShape(const QString &type);     // добавить фигуру, вернуть id
    void saveLinks(QGraphicsItem *item);       // сохранить связи фигуры
    void updateCounts();                       // пересчитать количество по типам

    QGraphicsScene *m_scene;       // графическая сцена
    QSqlTableModel *m_model;       // модель данных (таблица shapes)
    QTableView     *m_table;       // таблица на экране
    QLineEdit      *m_editNum;     // фильтр: номер фигуры
    QComboBox      *m_comboType;   // фильтр: тип фигуры
    QSpinBox       *m_spinCount;   // фильтр: количество фигур

    QList<Link> m_links;                  // все связи
    QMap<int, QGraphicsItem *> m_items;   // id -> фигура на сцене
};

#endif // MAINWINDOW_H