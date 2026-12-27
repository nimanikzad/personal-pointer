#pragma once

#include "../policy/Selection.h"

#include <QString>

namespace pp {

struct ProfileReadResult {
    KeyProfile profile = KeyProfile::defaults();
    QString error;
};

class ProfileStore {
public:
    static QString defaultPath();
    explicit ProfileStore(QString path = defaultPath());

    ProfileReadResult load() const;
    bool save(const KeyProfile &profile, QString *error = nullptr) const;

private:
    QString path_;
};

} // namespace pp
