#ifndef TOOLSTAB_H
#define TOOLSTAB_H

#include <QWidget>
#include <QLineEdit>
#include <QComboBox>
#include <QTextEdit>
#include <QLabel>
#include <QPushButton>
#include <QGroupBox>
#include <QCheckBox>
#include <QPlainTextEdit>

class QNetworkAccessManager;
class QTableWidget;
class PlatformInfo;

class ToolsTab : public QWidget
{
    Q_OBJECT

public:
    explicit ToolsTab(PlatformInfo *platform = nullptr, QWidget *parent = nullptr);
    ~ToolsTab() override;

private:
    QGroupBox *buildConversion();
    QGroupBox *buildCrypto();
    QGroupBox *buildTimestamp();
    QGroupBox *buildWebFetch();
    QGroupBox *buildOnlineTools();
    QGroupBox *buildNumCompare();
    QGroupBox *buildQrCode();
    QWidget *buildDesktopTools();
    QWidget *buildFileTools();
    QWidget *buildCryptoPack();
    QWidget *buildCompareTool();
    QLabel *mkResultLabel();

    PlatformInfo *m_platform = nullptr;

    // 进制转换
    QLineEdit *m_convInput = nullptr;
    QComboBox *m_convBase  = nullptr;
    QLabel *m_convBin = nullptr, *m_convOct = nullptr;
    QLabel *m_convDec = nullptr, *m_convHex = nullptr;

    // 加密/编码
    QTextEdit *m_cryptoInput    = nullptr;
    QLabel *m_hashMd5 = nullptr, *m_hashSha1 = nullptr, *m_hashSha256 = nullptr;
    QLabel *m_b64Encode = nullptr, *m_b64Decode = nullptr;

    // 时间戳换算
    QLineEdit *m_tsInput = nullptr;
    QPushButton *m_tsCurBtn = nullptr, *m_tsNowBtn = nullptr;
    QLabel *m_tsSec = nullptr, *m_tsMs = nullptr, *m_tsUs = nullptr;
    QLabel *m_tsLocal = nullptr, *m_tsUtc = nullptr;

    // Web 抓取
    QLineEdit *m_webUrl = nullptr;
    QPushButton *m_webBtn = nullptr, *m_webExtractLinks = nullptr;
    QPlainTextEdit *m_webOut = nullptr;

    // 在线小工具
    QLineEdit *m_weatherCity = nullptr;
    QWidget *m_weatherCardArea = nullptr;
    QLabel *m_weatherCityLabel = nullptr;
    QLineEdit *m_onlineIp = nullptr;
    QWidget *m_ipInfoGrid = nullptr;
    QComboBox *m_rateFrom = nullptr;
    QComboBox *m_rateTo = nullptr;
    QLineEdit *m_rateAmount = nullptr;
    QLabel *m_rateResult = nullptr;
    QComboBox *m_rateViewBase = nullptr;
    QTableWidget *m_rateTable = nullptr;
    QNetworkAccessManager *m_rateNam = nullptr;
    QNetworkAccessManager *m_rateViewNam = nullptr;
    // 编号对比
    QPlainTextEdit *m_ncLeftIn = nullptr, *m_ncRightIn = nullptr;
    QTextEdit *m_ncDiffOut = nullptr;     // 并排 diff：绿=两边都有，红=仅一侧
    QPushButton *m_ncGo = nullptr;
    QCheckBox *m_ncOnlyDiff = nullptr;    // 仅显示差异（去除一致项）

    // 二维码
    QLineEdit *m_qrInput = nullptr;
    QLabel *m_qrImage = nullptr;
    QPushButton *m_qrGen = nullptr;
    QPushButton *m_qrSave = nullptr;
    QNetworkAccessManager *m_qrNam = nullptr;
};

#endif // TOOLSTAB_H
