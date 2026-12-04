// 分配器回归探针。
// 新运行时通过 --wrap 接管全局 operator new/delete；此探针构造并析构
// std::vector<int>，确认默认分配路径不会递归、不会挂死、数据正确。
#include <cstdio>
#include <vector>

int main()
{
    {
        std::vector<int> 序列;
        序列.reserve(1024);
        for (int i = 0; i < 1024; ++i)
            序列.push_back(i * 2);
        if (序列.size() != 1024 || 序列[1023] != 2046)
        {
            std::puts("分配器探针失败：数据错误");
            return 1;
        }
    }
    std::puts("分配器探针通过");
    return 0;
}
