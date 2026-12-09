#pragma once

#include "profile.h"
#include <QStringList>
#include <vector>

//
// Loads user-defined profiles from all *.json files in a directory.
// Invalid files are skipped and a human-readable reason is appended to warnings.
// The profile id is the file name without extension.
//
std::vector<Profile> load_user_profiles(const QString &dir_path, QStringList &warnings);
