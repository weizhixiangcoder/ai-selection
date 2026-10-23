#include "processidentity.h"
#include <QFile>

namespace Selection {
bool relatedProcess(qint64 process, qint64 source)
{
    if (process <= 0 || source <= 0) return false;
    if (process == source) return true;
    for (int depth = 0; process > 1 && depth < 32; ++depth) {
        QFile stat(QString("/proc/%1/stat").arg(process));
        if (!stat.open(QIODevice::ReadOnly)) return false;
        const auto bytes = stat.readAll();
        const auto fields = bytes.mid(bytes.lastIndexOf(')') + 2).split(' ');
        if (fields.size() < 2) return false;
        process = fields.at(1).toLongLong();
        if (process == source) return true;
    }
    return false;
}
}
