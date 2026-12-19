#include "Jobs.h"

void Jobs::rethrowFailure (const jam::Array<std::exception_ptr>& failures)
{
    for (const auto& failure : failures)
    {
        if (failure != nullptr)
            std::rethrow_exception (failure);
    }
}
