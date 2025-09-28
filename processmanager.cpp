#include "processmanager.h"
#include <QProcess>
#include <QUdpSocket>
#include <QTextStream>
#include <QTimer>
#include <QDateTime>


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



    void ProcessManager::readStdouterr() {

        bool nothingToRead = true;
        do
        {
            nothingToRead = true;

            process->setReadChannel(QProcess::StandardError );
            if (process->canReadLine()) {
                QByteArray line = process->readLine();
                sendUdp(ETextMsg, EStdio, line.trimmed());
                nothingToRead = false;
            }

            process->setReadChannel(QProcess::StandardOutput );
            if (process->canReadLine()) {
                QByteArray line = process->readLine();
                sendUdp(ETextMsg, EStderr, line.trimmed() );
                nothingToRead = false;
            }
        }while( nothingToRead == false );

    }


    void ProcessManager::sendUdp(MsgType msg_type, ChannelType channel_type, const QByteArray &line) {
//        QByteArray message = QString("[%1][%2] %3").arg( prefix+"*"+program )
//                                 .arg(channel)
//                                 .arg(QString::fromUtf8(line).trimmed())
//                                 .toUtf8();
        Msg msg;
        msg.type = msg_type;
        msg.channelType = channel_type;
        strncpy( (char *)msg.processName, (char *)program.toUtf8().data(), 32 );
        strncpy( (char *)msg.prefix, (char *)prefix.toUtf8().data(), 16 );

        QByteArray message( (char *)&msg, sizeof(msg) );
        message += line; // Add payload

        if( verbose )
            qDebug() << line;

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

        startTime = QDateTime::currentDateTime().toTime_t();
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
        sendUdp(ETextMsg, EStderr,  "Process finished");

        qDebug() << "Process finished!";

    }


    ProcessInfo ProcessManager::getProcessInfo()
    {
        ProcessInfo processInfo;
        processInfo.processState = process->state();

        if( process->state() == QProcess::NotRunning )
        {

        }
        else
        {
            int pid = process->processId();
            QProcess ps;
            ps.start("ps", {"-p", QString::number(pid), "-o", "%cpu,rss"});
            ps.waitForFinished();
            QString output = ps.readAllStandardOutput();
            QStringList lines = output.split("\n", Qt::SkipEmptyParts);
            if (lines.size() < 2) return ProcessInfo();

            QStringList values = lines[1].simplified().split(" ");
            if (values.size() >= 2) {
                processInfo.cpuUsage = values[0].toDouble();
                processInfo.mem = values[1].toInt();
                processInfo.startTime = startTime;
            }
        }

        return processInfo;
    }


    void ProcessManager::onSecTimer()
    {
        ProcessInfo processInfo;
        processInfo = getProcessInfo( );

        sendUdp(EProcessInfoMsg, EStdio, QByteArray((char*)&processInfo, sizeof(processInfo) ) );
    }

