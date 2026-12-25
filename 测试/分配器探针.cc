// 分配器回归探针。
// 新运行时通过 --wrap 接管全局 operator new/delete；此探针直接走
// operator new[]/delete[] 与单个对象的 new/delete，确认接管路径不递归、
// 不挂死、数据正确。不依赖任何 C++ 标准库，只链接运行时 DLL 的导入库。
#include <stdio.h>

int main ()
{
  int 结果 = 0;

  const int 数量 = 1024;
  int *序列 = new int[数量];
  for (int i = 0; i < 数量; ++i)
    序列[i] = i * 2;
  if (序列[数量 - 1] != 2046)
    {
      puts ("分配器探针失败：数组数据错误");
      结果 = 1;
    }
  delete[] 序列;

  int *单项 = new int (7);
  if (*单项 != 7)
    {
      puts ("分配器探针失败：单项数据错误");
      结果 = 1;
    }
  delete 单项;

  if (!结果)
    puts ("分配器探针通过");
  return 结果;
}
