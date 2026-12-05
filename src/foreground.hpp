#pragma once

#include <string>
#include <vector>

namespace afx {

enum class ForegroundStatus {
    Success,
    Failure,
};

struct ForegroundResult {
    ForegroundStatus status = ForegroundStatus::Failure;
    std::vector<std::string> packages;
    std::string error;
};

ForegroundResult detectForeground();

}
