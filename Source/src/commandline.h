#ifndef COMMANDLINE_H
#define COMMANDLINE_H

#include <QStringList>

class QTextStream;

namespace commandline {

enum ExitCode {
    EqualExit = 0,
    DifferentExit = 1,
    ErrorExit = 2,
    CanceledExit = 3,
    ConflictExit = 4
};

bool isCliRequest(int argc, char* argv[]);
int run(const QStringList& arguments, QTextStream* output, QTextStream* errorOutput);

} // namespace commandline

#endif // COMMANDLINE_H
