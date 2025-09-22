#ifndef PROCESSMANAGER_H
#define PROCESSMANAGER_H


#include <QObject>
#include <QProcess>
#include <QUdpSocket>


class ProcessManager : public QObject
{
    Q_OBJECT
public:
    ProcessManager(const QString &program, const QStringList &args, QObject *parent = NULL);
    void setVerbose( bool _v );
    void setPrefix( const QString & _p );

private slots:
    void readStdout();
    void readStdouterr();
    void readStderr();
    void sendUdp(const QString &channel, const QByteArray &line);
    void processUdp();
    void startProcess();
    void killProcess();
    void restartProcess();
    void processFinished(int exitCode, QProcess::ExitStatus status);


    double getProcessInfo(int pid);

public slots:
    void onSecTimer();

private:
    QProcess *process;
    QUdpSocket *udpSocket;
    QString program;
    QStringList args;

    bool verbose;
    QString prefix;
};


#endif // PROCESSMANAGER_H
