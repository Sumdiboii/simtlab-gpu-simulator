#include <iostream>

#ifdef SIMTLAB_ENABLE_CUDA
int cuda_compiler_stub();
#endif

int main()
{
#ifdef SIMTLAB_ENABLE_CUDA
    if (cuda_compiler_stub() != 0) return 1;
#endif
    std::cout << "SimtLab CUDA reference project stub\n";
    return 0;
}
