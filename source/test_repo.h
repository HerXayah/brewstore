// SPDX-License-Identifier: MIT
// The test repository: one URL in test-repo.json, a GitHub repository (its
// latest release is looked up when installing) or a direct asset URL, shown
// as a package without a SHA-256.
#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "manifest.h"

/// Builds the package for a test repository URL. Returns false with a reason
/// in err when the URL cannot be used.
bool test_repo_package(const char* url, HbPackage* package, char* err, size_t err_size);

/// Checks the URL and saves it as the test repository.
bool test_repo_save(const char* url, char* err, size_t err_size);

/// Reads the saved test repository. Returns false with a reason in err when
/// there is none or it cannot be used.
bool test_repo_load(HbPackage* package, char* err, size_t err_size);
