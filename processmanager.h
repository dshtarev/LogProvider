#ifndef PROCESSMANAGER_H
#define PROCESSMANAGER_H


#include <QObject>
#include <QProcess>
#include <QUdpSocket>
#include <QList>
#include <cstdint>
#include <QHostAddress>
#include <time.h>

enum MsgType
{
    ETextMsg = 0,
    EProcessInfoMsg
};

enum ChannelType
{
    EStdio,
    EStderr
};

struct ProcessInfo
{
    double  cpuUsage;
    int     mem;
    uint32_t pid;
    uint32_t threadCount;
    uint32_t handleCount;
    uint64_t virtualMemKb;
    uint64_t peakWorkingSetKb;
    uint64_t uptimeSec;
    uint32_t restartCount;
    uint8_t processState;
    time_t  startTime;
    char    executablePath[260];
    char    arguments[512];
    char    workingDir[260];

};


struct Msg
{
    uint8_t type;
    uint8_t channelType;
    char    processName[32];
    char    prefix[16];
    char    payload[];
};

class ProcessManager : public QObject
{
    Q_OBJECT
public:
    ProcessManager(const QString &program,
                   const QStringList &args,
                   const QHostAddress &listenAddress = QHostAddress::Any,
                   quint16 listenPort = 12345,
                   const QHostAddress &collectorAddress = QHostAddress::LocalHost,
                   quint16 collectorPort = 54321,
                   bool autoRestart = false,
                   int restartMaxCount = 5,
                   int restartWindowSec = 60,
                   int restartBaseDelayMs = 500,
                   int restartMaxDelayMs = 10000,
                   QObject *parent = NULL);
    void setVerbose( bool _v );
    void setPrefix( const QString & _p );

private slots:
    void readStdouterr();
    void sendUdp(MsgType msg_type, ChannelType channel_type, const QByteArray &line);
    void processUdp();
    void startProcess();
    void killProcess();
    void pauseProcess();
    void restartProcess();
    void processFinished(int exitCode, QProcess::ExitStatus status);


    ProcessInfo getProcessInfo();

public slots:
    void onSecTimer();

private:
    void flushPendingText(QByteArray &pending, ChannelType channelType);

    QProcess *process;
    QUdpSocket *udpSocket;
    QString program;
    QStringList args;

    bool verbose;
    QString prefix;
    QByteArray pendingStdout;
    QByteArray pendingStderr;

    int respawnCount;
    time_t startTime;
    bool isPaused;
    bool autoRestart;
    bool manualStopRequested;
    int restartMaxCount;
    int restartWindowSec;
    int restartBaseDelayMs;
    int restartMaxDelayMs;
    int currentRestartDelayMs;
    QList<qint64> restartTimestampsMs;

    qint64 lastPid;
    quint64 lastProcessTime100ns;
    quint64 lastSampleTime100ns;
    QHostAddress listenAddress;
    quint16 listenPort;
    QHostAddress collectorAddress;
    quint16 collectorPort;

    bool suspendProcessByPid(qint64 pid);
    bool resumeProcessByPid(qint64 pid);
};


#endif // PROCESSMANAGER_H
