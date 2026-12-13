#include "shared/random.h"

#include <QRandomGenerator>

namespace akashi {

int randomInt(int f_min, int f_max)
{
    if (f_max <= f_min) {
        return f_min;
    }
    // In 64 bits, since f_max + 1 can be more than an int holds.
    return int(QRandomGenerator::system()->bounded(qint64(f_min), qint64(f_max) + 1));
}

} // namespace akashi
