#ifndef PROCESSMANAGER_H
#define PROCESSMANAGER_H


#include <QObject>
#include <QProcess>
#include <QUdpSocket>
#include <time.h>

enum MsgType
{
    ETextMsg,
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
    uint8_t processState;
    time_t  startTime;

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
    ProcessManager(const QString &program, const QStringList &args, QObject *parent = NULL);
    void setVerbose( bool _v );
    void setPrefix( const QString & _p );

private slots:
    void readStdouterr();
    void sendUdp(MsgType msg_type, ChannelType channel_type, const QByteArray &line);
    void processUdp();
    void startProcess();
    void killProcess();
    void restartProcess();
    void processFinished(int exitCode, QProcess::ExitStatus status);


    ProcessInfo getProcessInfo();

public slots:
    void onSecTimer();

private:
    QProcess *process;
    QUdpSocket *udpSocket;
    QString program;
    QStringList args;

    bool verbose;
    QString prefix;

    int respawnCount;
    time_t startTime;
};


#endif // PROCESSMANAGER_H
