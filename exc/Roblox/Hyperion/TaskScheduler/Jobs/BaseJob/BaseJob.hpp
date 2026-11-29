#pragma once

namespace TaskScheduler::Jobs {
    class BaseJobT {
    public:
        virtual bool Execute() = 0;
    };
}
