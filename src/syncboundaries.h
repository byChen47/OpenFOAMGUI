#ifndef SYNCBOUNDARIES_H
#define SYNCBOUNDARIES_H

#include <QString>
#include <QStringList>

// Utility class: sync blockMeshDict boundary patches to 0/ field files
class SyncBoundaries
{
public:
    // Sync boundary patches for a single case. Returns count of updated files.
    // updatedFiles receives absolute paths of modified field files.
    static int sync(const QString &casePath, QStringList *updatedFiles = nullptr,
                    QString *errorMsg = nullptr);

private:
    SyncBoundaries() = default;
};

#endif // SYNCBOUNDARIES_H
