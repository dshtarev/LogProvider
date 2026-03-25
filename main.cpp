#include <QCoreApplication>
#include <QCommandLineParser>
#include <QHostAddress>
#include "processmanager.h"

int main(int argc, char *argv[])
{
    QCoreApplication a(argc, argv);

    QCommandLineParser parser;
    parser.addHelpOption();

    QCommandLineOption verboseOpt("v", "Verbose output");
    parser.addOption(verboseOpt);

    QCommandLineOption prefixOpt("p", "Prefix", "prefix", "");
    parser.addOption(prefixOpt);

    QCommandLineOption listenIpOpt("listen-ip", "Provider listen IP", "ip", "0.0.0.0");
    QCommandLineOption listenPortOpt("listen-port", "Provider listen port", "port", "12345");
    QCommandLineOption collectorIpOpt("collector-ip", "Collector IP", "ip", "127.0.0.1");
    QCommandLineOption collectorPortOpt("collector-port", "Collector port", "port", "54321");
    QCommandLineOption autoRestartOpt("auto-restart", "Automatically restart process after crash");
    QCommandLineOption restartMaxOpt("restart-max", "Maximum auto-restarts per time window", "count", "5");
    QCommandLineOption restartWindowOpt("restart-window-sec", "Time window for restart limit (seconds)", "sec", "60");
    QCommandLineOption restartBaseDelayOpt("restart-base-delay-ms", "Initial auto-restart delay (ms)", "ms", "500");
    QCommandLineOption restartMaxDelayOpt("restart-max-delay-ms", "Maximum auto-restart delay (ms)", "ms", "10000");
    parser.addOption(listenIpOpt);
    parser.addOption(listenPortOpt);
    parser.addOption(collectorIpOpt);
    parser.addOption(collectorPortOpt);
    parser.addOption(autoRestartOpt);
    parser.addOption(restartMaxOpt);
    parser.addOption(restartWindowOpt);
    parser.addOption(restartBaseDelayOpt);
    parser.addOption(restartMaxDelayOpt);

    parser.addPositionalArgument("program", "Program path");
    parser.addPositionalArgument("args", "Arguments", "[args...]");

    parser.process(a);

    const bool verbose = parser.isSet(verboseOpt);
    const bool autoRestart = parser.isSet(autoRestartOpt);
    const QString prefix = parser.value(prefixOpt);

    QHostAddress listenIp(parser.value(listenIpOpt));
    QHostAddress collectorIp(parser.value(collectorIpOpt));
    quint16 listenPort = static_cast<quint16>(parser.value(listenPortOpt).toUShort());
    quint16 collectorPort = static_cast<quint16>(parser.value(collectorPortOpt).toUShort());
    int restartMax = parser.value(restartMaxOpt).toInt();
    int restartWindowSec = parser.value(restartWindowOpt).toInt();
    int restartBaseDelayMs = parser.value(restartBaseDelayOpt).toInt();
    int restartMaxDelayMs = parser.value(restartMaxDelayOpt).toInt();

    if (listenIp.isNull())
        listenIp = QHostAddress::Any;
    if (collectorIp.isNull())
        collectorIp = QHostAddress::LocalHost;
    if (listenPort == 0)
        listenPort = 12345;
    if (collectorPort == 0)
        collectorPort = 54321;
    if (restartMax <= 0)
        restartMax = 5;
    if (restartWindowSec <= 0)
        restartWindowSec = 60;
    if (restartBaseDelayMs <= 0)
        restartBaseDelayMs = 500;
    if (restartMaxDelayMs < restartBaseDelayMs)
        restartMaxDelayMs = restartBaseDelayMs;

    const QStringList positional = parser.positionalArguments();
    QString programName;
    QStringList programArgs;

    if (!positional.isEmpty()) {
        programName = positional.first();
        programArgs = positional.mid(1);
    } else {
        parser.showHelp(1);
    }

    ProcessManager manager(programName, programArgs, listenIp, listenPort, collectorIp, collectorPort, autoRestart,
                           restartMax, restartWindowSec, restartBaseDelayMs, restartMaxDelayMs);
    manager.setPrefix(prefix);
    manager.setVerbose(verbose);

    return a.exec();
}
