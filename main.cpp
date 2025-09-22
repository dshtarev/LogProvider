#include <QCoreApplication>
#include <QCommandLineParser>
#include "processmanager.h"

int main(int argc, char *argv[])
{
    QCoreApplication a(argc, argv);

    QCommandLineParser parser;
    parser.addHelpOption();

    // 🔹 Флаг -v
    QCommandLineOption verboseOpt("v", "Verbose output" );
    parser.addOption(verboseOpt);

    // 🔹 Опция -p <prefix>
    QCommandLineOption prefixOpt("p", "Prefix", "prefix", "");
    parser.addOption(prefixOpt);

    // 🔹 Позиционные аргументы: программа + её аргументы
    parser.addPositionalArgument("program", "Programm path");
    parser.addPositionalArgument("args", "Arguments", "[args...]");

    parser.process(a);

    bool verbose = parser.isSet(verboseOpt);
    QString prefix = parser.value(prefixOpt);

    QStringList positional = parser.positionalArguments();
    QString programName;
    QStringList programArgs;

    if (!positional.isEmpty()) {
        programName = positional.first();
        programArgs = positional.mid(1); // все последующие — аргументы программы
    }
    else
    {
        parser.showHelp(1);
    }


    ProcessManager manager(programName, programArgs);
    manager.setPrefix( prefix );
    manager.setVerbose( verbose );

    return a.exec();
}

