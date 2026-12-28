#pragma once
#include "program.h"

// The programs of the app. Every example has several versions: usually broken ones and correct ones.
namespace Examples {

struct Version {
    QString key;
    QString name;
};

QStringList keys();
QString displayName(const QString &example);
QString about(const QString &example);
QVector<int> threadCounts(const QString &example);   // the choices; the first one is the usual one
QVector<Version> versions(const QString &example);
Program create(const QString &example, const QString &version, int threads);

}
