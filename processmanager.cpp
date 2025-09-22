#include "processmanager.h"
#include <QProcess>
#include <QUdpSocket>
#include <QTextStream>
#include <QTimer>


ProcessManager::ProcessManager(const QString &program, const QStringList &args, QObject *parent)
        : QObject(parent), program(program), args(args)
    {
        udpSocket = new QUdpSocket(this);
        udpSocket->bind(QHostAddress::Any,12345);
        connect(udpSocket, SIGNAL(readyRead()), this, SLOT(processUdp() ) );

        process = new QProcess(this);
        //        process->setStandardOutputFile("./out.txt");
        //        process->setStandardErrorFile("./err.txt");
        //        connect(process, SIGNAL( readyReadStandardOutput()), this, SLOT(readStdout()));
        //        connect(process, SIGNAL(readyReadStandardError()), this, SLOT(readStderr()));
        connect(process, SIGNAL(finished(int,QProcess::ExitStatus)),
                this, SLOT(processFinished(int,QProcess::ExitStatus)) );

                qDebug() << "ZZZZ";

        startProcess();

        QTimer * tmr = new QTimer(this);
        connect( tmr, SIGNAL(timeout()), this, SLOT(readStdouterr()) );
        tmr->start(50);

        QTimer * secTimer = new QTimer(this);
        connect( secTimer, SIGNAL(timeout()), this, SLOT(onSecTimer()) );
        secTimer->start(1000);

    }

    void ProcessManager::setVerbose( bool _v )
    {
        verbose = _v;
    }

    void ProcessManager::setPrefix( const QString & _p )
    {
        prefix = _p;
    }


    void ProcessManager::readStdout() {
        while (process->canReadLine()) {
            QByteArray line = process->readLine();
            sendUdp("stdout", line);
        }
    }

    void ProcessManager::readStdouterr() {


        qDebug() << "SSS";

        bool nothingToRead = true;
        do
        {
            nothingToRead = true;

            process->setReadChannel(QProcess::StandardError );
            if (process->canReadLine()) {
                QByteArray line = process->readLine();
                sendUdp("stderr", line);
                nothingToRead = false;
            }

            process->setReadChannel(QProcess::StandardOutput );
            if (process->canReadLine()) {
                QByteArray line = process->readLine();
                sendUdp("stdout", line);
                nothingToRead = false;
            }
        }while( nothingToRead == false );

    }

    void ProcessManager::readStderr() {
        while (process->canReadLine()) {
            QByteArray line = process->readLine();
            sendUdp("stderr", line);
        }
    }

    void ProcessManager::sendUdp(const QString &channel, const QByteArray &line) {
        QByteArray message = QString("[%1][%2] %3").arg( prefix+"*"+program )
                                 .arg(channel)
                                 .arg(QString::fromUtf8(line).trimmed())
                                 .toUtf8();

        if( verbose )
            qDebug() << message;
        udpSocket->writeDatagram(message, QHostAddress::LocalHost, 54321);
    }

    void ProcessManager::processUdp() {
        while (udpSocket->hasPendingDatagrams()) {
            QByteArray datagram;
            datagram.resize(int(udpSocket->pendingDatagramSize()));
            QHostAddress sender;
            quint16 senderPort;
            udpSocket->readDatagram(datagram.data(), datagram.size(), &sender, &senderPort);

            QString cmd = QString::fromUtf8(datagram).trimmed().toLower();
            if (cmd == "start") {
                startProcess();
            } else if (cmd == "kill") {
                killProcess();
            } else if (cmd == "restart") {
                restartProcess();
            }
        }
    }

    void ProcessManager::startProcess() {
        if (process->state() == QProcess::Running)
            return;
        process->start(program, args);
    }

    void ProcessManager::killProcess() {
        if (process->state() == QProcess::Running)
            process->kill();
    }

    void ProcessManager::restartProcess() {
        killProcess();

        QTimer::singleShot(100, this, SLOT(startProcess()));
    }

    void ProcessManager::processFinished(int exitCode, QProcess::ExitStatus status) {
        Q_UNUSED(exitCode);
        Q_UNUSED(status);
        sendUdp("stdout", "[Process finished]");
    }


    double ProcessManager::getProcessInfo(int pid)
    {
        QProcess ps;
        ps.start("ps", {"-p", QString::number(pid), "-o", "%cpu="});
        ps.waitForFinished();
        QByteArray cpuOutput = ps.readAllStandardOutput();
        double cpuUsage = cpuOutput.trimmed().toDouble();

        return cpuUsage;
    }


    void ProcessManager::onSecTimer()
    {
        if( process->state() == QProcess::Running )
        {
            double cpu = getProcessInfo( process->processId() );
            sendUdp("info",QString("run %1").arg(cpu).toUtf8() );
        }

        qDebug() << "DDD";

    }

