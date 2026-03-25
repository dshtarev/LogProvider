#include "processmanager.h"
#include <QProcess>
#include <QUdpSocket>
#include <QTextStream>
#include <QTimer>
#include <QDateTime>
#include <QFileInfo>
#include <QProcessEnvironment>
#include <QDir>
#include <cstring>
#include <cstddef>

#ifdef Q_OS_WIN
#include <windows.h>
#include <psapi.h>
#include <tlhelp32.h>
#else
#include <signal.h>
#endif


ProcessManager::ProcessManager(const QString &program,
                               const QStringList &args,
                               const QHostAddress &listenAddress,
                               quint16 listenPort,
                               const QHostAddress &collectorAddress,
                               quint16 collectorPort,
                               bool autoRestart,
                               int restartMaxCount,
                               int restartWindowSec,
                               int restartBaseDelayMs,
                               int restartMaxDelayMs,
                               QObject *parent)
        : QObject(parent),
          program(program),
          args(args),
          respawnCount(0),
          isPaused(false),
          autoRestart(autoRestart),
          manualStopRequested(false),
          restartMaxCount(restartMaxCount),
          restartWindowSec(restartWindowSec),
          restartBaseDelayMs(restartBaseDelayMs),
          restartMaxDelayMs(restartMaxDelayMs),
          currentRestartDelayMs(restartBaseDelayMs),
          lastPid(0),
          lastProcessTime100ns(0),
          lastSampleTime100ns(0),
          listenAddress(listenAddress),
          listenPort(listenPort),
          collectorAddress(collectorAddress),
          collectorPort(collectorPort)
    {
        udpSocket = new QUdpSocket(this);
        if (!udpSocket->bind(listenAddress, listenPort))
            qWarning() << "Failed to bind provider UDP socket to" << listenAddress.toString() << ":" << listenPort;
        connect(udpSocket, SIGNAL(readyRead()), this, SLOT(processUdp() ) );

        process = new QProcess(this);
        process->setProcessChannelMode(QProcess::SeparateChannels);
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert("PYTHONUNBUFFERED", "1");
        process->setProcessEnvironment(env);
        //        process->setStandardOutputFile("./out.txt");
        //        process->setStandardErrorFile("./err.txt");
        //        connect(process, SIGNAL( readyReadStandardOutput()), this, SLOT(readStdout()));
        //        connect(process, SIGNAL(readyReadStandardError()), this, SLOT(readStderr()));
        connect(process, SIGNAL(readyReadStandardOutput()), this, SLOT(readStdouterr()));
        connect(process, SIGNAL(readyReadStandardError()), this, SLOT(readStdouterr()));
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
        const QByteArray errChunk = process->readAllStandardError();
        if (!errChunk.isEmpty())
        {
            pendingStderr += errChunk;
            flushPendingText(pendingStderr, EStderr);
        }

        const QByteArray outChunk = process->readAllStandardOutput();
        if (!outChunk.isEmpty())
        {
            pendingStdout += outChunk;
            flushPendingText(pendingStdout, EStdio);
        }
    }


    void ProcessManager::sendUdp(MsgType msg_type, ChannelType channel_type, const QByteArray &line) {
//        QByteArray message = QString("[%1][%2] %3").arg( prefix+"*"+program )
//                                 .arg(channel)
//                                 .arg(QString::fromUtf8(line).trimmed())
//                                 .toUtf8();
        Msg msg = {};
        msg.type = msg_type;
        msg.channelType = channel_type;
        strncpy( (char *)msg.processName, (char *)program.toUtf8().data(), sizeof(msg.processName)-1 );
        strncpy( (char *)msg.prefix, (char *)prefix.toUtf8().data(), sizeof(msg.prefix)-1 );

        QByteArray message( (char *)&msg, sizeof(msg) );
        message += line; // Add payload
        if( msg_type == ETextMsg )
            message.push_back('\0');

        if( verbose )
        {
            qDebug() << line;
        }

        udpSocket->writeDatagram(message, collectorAddress, collectorPort);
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
            } else if (cmd == "pause") {
                pauseProcess();
            } else if (cmd == "restart") {
                restartProcess();
            }
        }
    }

    void ProcessManager::startProcess() {
        if (process->state() == QProcess::Running)
            return;

        manualStopRequested = false;
        startTime = QDateTime::currentDateTime().toSecsSinceEpoch();
        isPaused = false;
        lastPid = 0;
        lastProcessTime100ns = 0;
        lastSampleTime100ns = 0;
        pendingStdout.clear();
        pendingStderr.clear();
        QString runProgram = program;
        QStringList runArgs = args;
        const QString baseName = QFileInfo(program).fileName().toLower();
        if (baseName.startsWith("python") && !runArgs.contains("-u"))
            runArgs.prepend("-u");

        process->start(runProgram, runArgs, QIODevice::ReadOnly | QIODevice::Unbuffered);
    }

    void ProcessManager::killProcess() {
        manualStopRequested = true;
        isPaused = false;
        if (process->state() == QProcess::Running)
            process->kill();
    }

    void ProcessManager::pauseProcess() {
        if (process->state() != QProcess::Running)
            return;

        const qint64 pid = process->processId();
        bool ok = false;
        if (isPaused)
        {
            ok = resumeProcessByPid(pid);
            if (ok)
                isPaused = false;
        }
        else
        {
            ok = suspendProcessByPid(pid);
            if (ok)
                isPaused = true;
        }

        if (!ok)
            sendUdp(ETextMsg, EStderr, "Pause/resume command failed");
    }

    void ProcessManager::restartProcess() {
        manualStopRequested = true;
        killProcess();

        QTimer::singleShot(100, this, SLOT(startProcess()));
    }

    void ProcessManager::processFinished(int exitCode, QProcess::ExitStatus status) {
        isPaused = false;
        if (!pendingStderr.trimmed().isEmpty())
            sendUdp(ETextMsg, EStderr, pendingStderr.trimmed());
        if (!pendingStdout.trimmed().isEmpty())
            sendUdp(ETextMsg, EStdio, pendingStdout.trimmed());
        pendingStdout.clear();
        pendingStderr.clear();
        sendUdp(ETextMsg, EStderr,  "Process finished");

        qDebug() << "Process finished!";

        const bool crashed = (status == QProcess::CrashExit) || (exitCode != 0);
        if (autoRestart && !manualStopRequested && crashed)
        {
            const qint64 now = QDateTime::currentMSecsSinceEpoch();
            while (!restartTimestampsMs.isEmpty() &&
                   (now - restartTimestampsMs.first()) > (static_cast<qint64>(restartWindowSec) * 1000))
            {
                restartTimestampsMs.removeFirst();
            }

            if (restartTimestampsMs.size() >= restartMaxCount)
            {
                sendUdp(ETextMsg, EStderr,
                        QString("Auto-restart suppressed: %1 restarts within %2 sec")
                        .arg(restartMaxCount).arg(restartWindowSec).toUtf8());
                return;
            }

            respawnCount++;
            restartTimestampsMs.append(now);
            sendUdp(ETextMsg, EStderr,
                    QString("Auto-restart #%1 after process failure (delay %2 ms)")
                    .arg(respawnCount).arg(currentRestartDelayMs).toUtf8());
            QTimer::singleShot(currentRestartDelayMs, this, SLOT(startProcess()));
            currentRestartDelayMs = qMin(currentRestartDelayMs * 2, restartMaxDelayMs);
        }
        else
        {
            currentRestartDelayMs = restartBaseDelayMs;
            restartTimestampsMs.clear();
        }
    }


    ProcessInfo ProcessManager::getProcessInfo()
    {
        ProcessInfo processInfo = {};
        processInfo.processState = process->state();
        processInfo.startTime = startTime;
        processInfo.uptimeSec = (process->state() == QProcess::Running && startTime > 0)
                ? (QDateTime::currentSecsSinceEpoch() - startTime)
                : 0;
        processInfo.restartCount = static_cast<uint32_t>(respawnCount);

        const QByteArray exeUtf8 = QDir::toNativeSeparators(program).toUtf8();
        const QByteArray argsUtf8 = args.join(" ").toUtf8();
        QString wdString = process->workingDirectory();
        if (wdString.isEmpty())
            wdString = QDir::currentPath();
        const QByteArray wdUtf8 = QDir::toNativeSeparators(wdString).toUtf8();
        strncpy(processInfo.executablePath, exeUtf8.constData(), sizeof(processInfo.executablePath) - 1);
        strncpy(processInfo.arguments, argsUtf8.constData(), sizeof(processInfo.arguments) - 1);
        strncpy(processInfo.workingDir, wdUtf8.constData(), sizeof(processInfo.workingDir) - 1);
        if (isPaused && process->state() == QProcess::Running)
            processInfo.processState = 2;

        if( process->state() == QProcess::NotRunning )
        {
            lastPid = 0;
            lastProcessTime100ns = 0;
            lastSampleTime100ns = 0;
        }
        else
        {
            qint64 pid = process->processId();
            processInfo.pid = static_cast<uint32_t>(pid);
#ifdef Q_OS_WIN
            HANDLE hProcess = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, static_cast<DWORD>(pid));
            if (hProcess == NULL)
                return processInfo;

            FILETIME createTime = {}, exitTime = {}, kernelTime = {}, userTime = {};
            FILETIME now = {};
            if (GetProcessTimes(hProcess, &createTime, &exitTime, &kernelTime, &userTime))
            {
                ULARGE_INTEGER kernel;
                kernel.LowPart = kernelTime.dwLowDateTime;
                kernel.HighPart = kernelTime.dwHighDateTime;

                ULARGE_INTEGER user;
                user.LowPart = userTime.dwLowDateTime;
                user.HighPart = userTime.dwHighDateTime;

                const quint64 currentProcessTime100ns = kernel.QuadPart + user.QuadPart;

                GetSystemTimeAsFileTime(&now);
                ULARGE_INTEGER sampleTime;
                sampleTime.LowPart = now.dwLowDateTime;
                sampleTime.HighPart = now.dwHighDateTime;
                const quint64 currentSampleTime100ns = sampleTime.QuadPart;

                if (pid != lastPid)
                {
                    lastPid = pid;
                    lastProcessTime100ns = currentProcessTime100ns;
                    lastSampleTime100ns = currentSampleTime100ns;
                    processInfo.cpuUsage = 0.0;
                }
                else if (currentSampleTime100ns > lastSampleTime100ns)
                {
                    const quint64 procDelta = currentProcessTime100ns - lastProcessTime100ns;
                    const quint64 wallDelta = currentSampleTime100ns - lastSampleTime100ns;
                    processInfo.cpuUsage = (static_cast<double>(procDelta) / static_cast<double>(wallDelta)) * 100.0;
                    lastProcessTime100ns = currentProcessTime100ns;
                    lastSampleTime100ns = currentSampleTime100ns;
                }
            }

            PROCESS_MEMORY_COUNTERS_EX memoryCounters;
            memset(&memoryCounters, 0, sizeof(memoryCounters));
            memoryCounters.cb = sizeof(memoryCounters);
            if (GetProcessMemoryInfo(hProcess, reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memoryCounters), sizeof(memoryCounters)))
            {
                processInfo.mem = static_cast<int>(memoryCounters.WorkingSetSize / 1024);
                processInfo.virtualMemKb = static_cast<uint64_t>(memoryCounters.PrivateUsage / 1024);
                processInfo.peakWorkingSetKb = static_cast<uint64_t>(memoryCounters.PeakWorkingSetSize / 1024);
            }

            DWORD processHandleCount = 0;
            if (GetProcessHandleCount(hProcess, &processHandleCount))
            {
                processInfo.handleCount = static_cast<uint32_t>(processHandleCount);
            }

            HANDLE threadSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
            if (threadSnapshot != INVALID_HANDLE_VALUE)
            {
                THREADENTRY32 threadEntry;
                memset(&threadEntry, 0, sizeof(threadEntry));
                threadEntry.dwSize = sizeof(threadEntry);
                if (Thread32First(threadSnapshot, &threadEntry))
                {
                    do {
                        if (threadEntry.th32OwnerProcessID == static_cast<DWORD>(pid))
                            processInfo.threadCount++;
                    } while (Thread32Next(threadSnapshot, &threadEntry));
                }
                CloseHandle(threadSnapshot);
            }

            CloseHandle(hProcess);
#else
            QProcess ps;
            ps.start("ps", {"-p", QString::number(pid), "-o", "%cpu,rss"});
            ps.waitForFinished();
            QString output = ps.readAllStandardOutput();
            QStringList lines = output.split("\n", Qt::SkipEmptyParts);
            if (lines.size() < 2) return processInfo;

            QStringList values = lines[1].simplified().split(" ");
            if (values.size() >= 2) {
                processInfo.cpuUsage = values[0].toDouble();
                processInfo.mem = values[1].toInt();
            }
#endif
        }

        return processInfo;
    }

    void ProcessManager::flushPendingText(QByteArray &pending, ChannelType channelType)
    {
        pending.replace('\r', '\n');

        int newlinePos = pending.indexOf('\n');
        while (newlinePos >= 0)
        {
            QByteArray line = pending.left(newlinePos);
            line = line.trimmed();
            if (!line.isEmpty())
                sendUdp(ETextMsg, channelType, line);
            pending.remove(0, newlinePos + 1);
            newlinePos = pending.indexOf('\n');
        }

        if (!pending.isEmpty())
        {
            QByteArray tail = pending.trimmed();
            if (!tail.isEmpty())
                sendUdp(ETextMsg, channelType, tail);
            pending.clear();
        }
    }

    bool ProcessManager::suspendProcessByPid(qint64 pid)
    {
#ifdef Q_OS_WIN
        HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        if (snapshot == INVALID_HANDLE_VALUE)
            return false;

        THREADENTRY32 entry;
        memset(&entry, 0, sizeof(entry));
        entry.dwSize = sizeof(entry);
        bool changed = false;

        if (Thread32First(snapshot, &entry))
        {
            do {
                if (entry.th32OwnerProcessID == static_cast<DWORD>(pid))
                {
                    HANDLE thread = OpenThread(THREAD_SUSPEND_RESUME, FALSE, entry.th32ThreadID);
                    if (thread != NULL)
                    {
                        if (SuspendThread(thread) != static_cast<DWORD>(-1))
                            changed = true;
                        CloseHandle(thread);
                    }
                }
            } while (Thread32Next(snapshot, &entry));
        }

        CloseHandle(snapshot);
        return changed;
#else
        return ::kill(static_cast<pid_t>(pid), SIGSTOP) == 0;
#endif
    }

    bool ProcessManager::resumeProcessByPid(qint64 pid)
    {
#ifdef Q_OS_WIN
        HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        if (snapshot == INVALID_HANDLE_VALUE)
            return false;

        THREADENTRY32 entry;
        memset(&entry, 0, sizeof(entry));
        entry.dwSize = sizeof(entry);
        bool changed = false;

        if (Thread32First(snapshot, &entry))
        {
            do {
                if (entry.th32OwnerProcessID == static_cast<DWORD>(pid))
                {
                    HANDLE thread = OpenThread(THREAD_SUSPEND_RESUME, FALSE, entry.th32ThreadID);
                    if (thread != NULL)
                    {
                        DWORD resumeResult = ResumeThread(thread);
                        while (resumeResult > 1)
                            resumeResult = ResumeThread(thread);
                        if (resumeResult != static_cast<DWORD>(-1))
                            changed = true;
                        CloseHandle(thread);
                    }
                }
            } while (Thread32Next(snapshot, &entry));
        }

        CloseHandle(snapshot);
        return changed;
#else
        return ::kill(static_cast<pid_t>(pid), SIGCONT) == 0;
#endif
    }


    void ProcessManager::onSecTimer()
    {
        ProcessInfo processInfo;
        processInfo = getProcessInfo( );

        sendUdp(EProcessInfoMsg, EStdio, QByteArray((char*)&processInfo, sizeof(processInfo) ) );
    }

