#ifndef SETTINGSTAB_H
#define SETTINGSTAB_H

#include <QWidget>

class QCheckBox;
class QVBoxLayout;
class QComboBox;
class QLineEdit;
class QTableWidget;
class QPushButton;

class SettingsTab : public QWidget
{
    Q_OBJECT
public:
    explicit SettingsTab(QWidget *parent = nullptr);

private:
    void addStringRow(const QString &key, const QString &label, QVBoxLayout *target);
    void addBoolRow(const QString &key, const QString &label, QVBoxLayout *target);
    void addBoolRowDefaultOff(const QString &key, const QString &label, QVBoxLayout *target);
    void addPortRow(const QString &key, const QString &label, QVBoxLayout *target);
    void addAiSection(QVBoxLayout *mainLayout);
    void buildRemoteConfigManager(QVBoxLayout *target);
    void refreshRemoteConfigTable();
    void commitRemoteTableEdits();

private:
    QComboBox *m_model = nullptr;
    QLineEdit *m_apiKey = nullptr;
    QTableWidget *m_remoteTable = nullptr;
    QPushButton *m_remoteAddBtn = nullptr;
    QPushButton *m_remoteDelBtn = nullptr;
    bool m_remoteBuildingTable = false;   // 防止刷新表格时误触发 cellChanged 回写
};

#endif // SETTINGSTAB_H