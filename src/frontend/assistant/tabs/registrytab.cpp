#include "registrytab.h"

#include <QVBoxLayout>
#include <QSplitter>
#include <QTreeWidget>
#include <QTableWidget>
#include <QHeaderView>
#include <QAbstractItemView>
#include <QLabel>

#include <cstring>
#include <vector>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {

#ifdef Q_OS_WIN
HKEY rootHandle(const QString &hiveName)
{
    if (hiveName == QLatin1String("HKEY_CLASSES_ROOT"))   return HKEY_CLASSES_ROOT;
    if (hiveName == QLatin1String("HKEY_CURRENT_USER"))   return HKEY_CURRENT_USER;
    if (hiveName == QLatin1String("HKEY_LOCAL_MACHINE"))  return HKEY_LOCAL_MACHINE;
    if (hiveName == QLatin1String("HKEY_USERS"))          return HKEY_USERS;
    if (hiveName == QLatin1String("HKEY_CURRENT_CONFIG")) return HKEY_CURRENT_CONFIG;
    return nullptr;
}

// 打开完整路径（如 "HKEY_LOCAL_MACHINE\SOFTWARE\..."）对应的键
bool openKey(const QString &fullPath, HKEY &out)
{
    const int sep = fullPath.indexOf(QLatin1Char('\\'));
    const QString hiveName = (sep < 0) ? fullPath : fullPath.left(sep);
    const QString subKey = (sep < 0) ? QString() : fullPath.mid(sep + 1);
    const HKEY root = rootHandle(hiveName);
    if (!root)
        return false;
    const std::wstring ws = subKey.toStdWString();
    return RegOpenKeyExW(root, ws.c_str(), 0, KEY_READ, &out) == ERROR_SUCCESS;
}

QString typeName(DWORD type)
{
    switch (type) {
    case REG_SZ:                          return QLatin1String("REG_SZ");
    case REG_EXPAND_SZ:                   return QLatin1String("REG_EXPAND_SZ");
    case REG_MULTI_SZ:                    return QLatin1String("REG_MULTI_SZ");
    case REG_DWORD:                       return QLatin1String("REG_DWORD");
    case REG_QWORD:                       return QLatin1String("REG_QWORD");
    case REG_BINARY:                      return QLatin1String("REG_BINARY");
    case REG_NONE:                        return QLatin1String("REG_NONE");
    case REG_LINK:                        return QLatin1String("REG_LINK");
    case REG_RESOURCE_LIST:               return QLatin1String("REG_RESOURCE_LIST");
    case REG_FULL_RESOURCE_DESCRIPTOR:    return QLatin1String("REG_FULL_RESOURCE_DESCRIPTOR");
    case REG_RESOURCE_REQUIREMENTS_LIST:  return QLatin1String("REG_RESOURCE_REQUIREMENTS_LIST");
    default:                              return QString(QLatin1String("0x%1")).arg(type, 0, 16);
    }
}

QString formatData(DWORD type, const QByteArray &raw)
{
    switch (type) {
    case REG_SZ:
    case REG_EXPAND_SZ: {
        if (raw.isEmpty())
            return QString();
        QString s = QString::fromWCharArray(reinterpret_cast<const wchar_t *>(raw.constData()),
                                            raw.size() / 2);
        while (s.endsWith(QLatin1Char('\0')))
            s.chop(1);
        return s;
    }
    case REG_MULTI_SZ: {
        if (raw.isEmpty())
            return QString();
        const QString s = QString::fromWCharArray(reinterpret_cast<const wchar_t *>(raw.constData()),
                                                  raw.size() / 2);
        QStringList parts;
        for (const QString &p : s.split(QLatin1Char('\0'))) {
            if (!p.isEmpty())
                parts << p;
        }
        return parts.join(QLatin1Char('\n'));
    }
    case REG_DWORD: {
        if (raw.size() < 4)
            return QString();
        quint32 v = 0;
        std::memcpy(&v, raw.constData(), 4);
        return QString(QLatin1String("0x%1 (%2)")).arg(v, 8, 16, QLatin1Char('0')).arg(v);
    }
    case REG_QWORD: {
        if (raw.size() < 8)
            return QString();
        quint64 v = 0;
        std::memcpy(&v, raw.constData(), 8);
        return QString(QLatin1String("0x%1 (%2)")).arg(v, 16, 16, QLatin1Char('0')).arg(v);
    }
    case REG_BINARY: {
        const int limit = 512; // 避免超大二进制拖慢界面
        const int n = qMin(raw.size(), limit);
        QString hex;
        for (int i = 0; i < n; ++i) {
            if (i)
                hex += QLatin1Char(' ');
            hex += QString(QLatin1String("%1")).arg(static_cast<quint8>(raw.at(i)), 2, 16, QLatin1Char('0'));
        }
        if (raw.size() > limit)
            hex += QLatin1String(" ...");
        return hex;
    }
    default:
        return QLatin1String(raw.toHex(' '));
    }
}
#endif // Q_OS_WIN

} // namespace

RegistryTab::RegistryTab(QWidget *parent)
    : QWidget(parent)
{
    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(4, 4, 4, 4);

    m_pathLabel = new QLabel;
    m_pathLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_pathLabel->setStyleSheet(QStringLiteral("color:#8ab4f8;"));
    mainLayout->addWidget(m_pathLabel);

    auto *splitter = new QSplitter(Qt::Horizontal);

    m_tree = new QTreeWidget;
    m_tree->setHeaderLabel(QStringLiteral("注册表键"));
    m_tree->setColumnCount(1);
    m_tree->setMinimumWidth(280);
    m_tree->setUniformRowHeights(true);
    m_tree->setAnimated(false);

    m_values = new QTableWidget(0, 3);
    m_values->setHorizontalHeaderLabels({QStringLiteral("名称"), QStringLiteral("类型"), QStringLiteral("数据")});
    m_values->horizontalHeader()->setStretchLastSection(true);
    m_values->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_values->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_values->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_values->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_values->setAlternatingRowColors(true);
    m_values->verticalHeader()->setVisible(false);

    splitter->addWidget(m_tree);
    splitter->addWidget(m_values);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    mainLayout->addWidget(splitter, 1);

    connect(m_tree, &QTreeWidget::itemExpanded, this, &RegistryTab::onItemExpanded);
    connect(m_tree, &QTreeWidget::currentItemChanged, this, &RegistryTab::onCurrentItemChanged);

    buildHiveRoots();
}

void RegistryTab::buildHiveRoots()
{
#ifdef Q_OS_WIN
    const char *hives[] = {
        "HKEY_CLASSES_ROOT",
        "HKEY_CURRENT_USER",
        "HKEY_LOCAL_MACHINE",
        "HKEY_USERS",
        "HKEY_CURRENT_CONFIG",
    };
    for (const char *h : hives) {
        auto *item = new QTreeWidgetItem(m_tree, QStringList{QString::fromLatin1(h)});
        item->setData(0, Qt::UserRole, QString::fromLatin1(h));
        // 占位子项：让根键显示展开箭头并触发懒加载
        item->addChild(new QTreeWidgetItem(QStringList{QString()}));
    }
    if (m_tree->topLevelItemCount() > 0)
        m_tree->setCurrentItem(m_tree->topLevelItem(0));
#else
    m_tree->addTopLevelItem(new QTreeWidgetItem(QStringList{QStringLiteral("仅 Windows 支持注册表浏览")}));
#endif
}

void RegistryTab::onItemExpanded(QTreeWidgetItem *item)
{
    loadSubkeys(item);
}

void RegistryTab::onCurrentItemChanged(QTreeWidgetItem *current, QTreeWidgetItem *previous)
{
    Q_UNUSED(previous);
    if (!current)
        return;
    showValues(current->data(0, Qt::UserRole).toString());
}

void RegistryTab::loadSubkeys(QTreeWidgetItem *item)
{
#ifdef Q_OS_WIN
    if (item->data(0, Qt::UserRole + 1).toBool())
        return; // 已加载

    // 移除占位子项（空路径即为占位）
    QList<QTreeWidgetItem *> placeholders;
    for (int i = 0; i < item->childCount(); ++i) {
        QTreeWidgetItem *c = item->child(i);
        if (c->data(0, Qt::UserRole).toString().isEmpty())
            placeholders << c;
    }
    qDeleteAll(placeholders);

    const QString keyPath = item->data(0, Qt::UserRole).toString();
    HKEY hKey = nullptr;
    if (!openKey(keyPath, hKey)) {
        item->setData(0, Qt::UserRole + 1, true);
        return;
    }

    DWORD subKeyCount = 0;
    DWORD maxNameLen = 0;
    RegQueryInfoKeyW(hKey, nullptr, nullptr, nullptr, &subKeyCount, &maxNameLen,
                     nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);

    for (DWORD i = 0; i < subKeyCount; ++i) {
        std::vector<wchar_t> buf(static_cast<size_t>(maxNameLen) + 1);
        DWORD nameLen = maxNameLen + 1;
        if (RegEnumKeyExW(hKey, i, buf.data(), &nameLen, nullptr, nullptr, nullptr, nullptr)
            != ERROR_SUCCESS) {
            continue;
        }
        const QString name = QString::fromWCharArray(buf.data(), static_cast<int>(nameLen));
        auto *child = new QTreeWidgetItem(item, QStringList{name});
        child->setData(0, Qt::UserRole, keyPath + QLatin1Char('\\') + name);
        child->addChild(new QTreeWidgetItem(QStringList{QString()}));
    }

    RegCloseKey(hKey);
    item->sortChildren(0, Qt::AscendingOrder);
    item->setData(0, Qt::UserRole + 1, true);
#else
    Q_UNUSED(item);
#endif
}

void RegistryTab::showValues(const QString &keyPath)
{
    m_pathLabel->setText(QStringLiteral("位置： ") + keyPath);
    m_values->setRowCount(0);

#ifdef Q_OS_WIN
    HKEY hKey = nullptr;
    if (!openKey(keyPath, hKey))
        return;

    DWORD valueCount = 0;
    DWORD maxNameLen = 0;
    DWORD maxDataLen = 0;
    RegQueryInfoKeyW(hKey, nullptr, nullptr, nullptr, nullptr, nullptr,
                     nullptr, &valueCount, &maxNameLen, &maxDataLen, nullptr, nullptr);

    for (DWORD i = 0; i < valueCount; ++i) {
        std::vector<wchar_t> nameBuf(static_cast<size_t>(maxNameLen) + 1);
        DWORD nameLen = maxNameLen + 1;
        std::vector<BYTE> dataBuf(maxDataLen > 0 ? maxDataLen : 1);
        DWORD dataLen = maxDataLen;
        DWORD type = 0;

        const LONG r = RegEnumValueW(hKey, i, nameBuf.data(), &nameLen, nullptr,
                                     &type, dataBuf.data(), &dataLen);
        if (r != ERROR_SUCCESS)
            continue;

        const QString name = (nameLen > 0)
            ? QString::fromWCharArray(nameBuf.data(), static_cast<int>(nameLen))
            : QStringLiteral("(默认)");
        const QByteArray raw(reinterpret_cast<const char *>(dataBuf.data()),
                             static_cast<int>(dataLen));

        const int row = m_values->rowCount();
        m_values->insertRow(row);
        m_values->setItem(row, 0, new QTableWidgetItem(name));
        m_values->setItem(row, 1, new QTableWidgetItem(typeName(type)));
        m_values->setItem(row, 2, new QTableWidgetItem(formatData(type, raw)));
    }

    RegCloseKey(hKey);
#else
    Q_UNUSED(keyPath);
#endif
}