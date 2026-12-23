#ifndef SETTINGSTAB_H
#define SETTINGSTAB_H

#include <QWidget>

class QCheckBox;
class QVBoxLayout;
class QComboBox;
class QLineEdit;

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

private:
    QComboBox *m_model = nullptr;
    QLineEdit *m_apiKey = nullptr;
};

#endif // SETTINGSTAB_H