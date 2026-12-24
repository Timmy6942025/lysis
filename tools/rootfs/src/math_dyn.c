#include <stdio.h>
#include <math.h>

int main(void) {
  double a = 2.0;
  printf("sqrt %.6f\n", sqrt(a));
  printf("sin %.6f\n", sin(0.5));
  printf("cos %.6f\n", cos(0.5));
  printf("pow %.6f\n", pow(2.0, 10.0));
  printf("log %.6f exp %.6f\n", log(2.718281828459045), exp(1.0));
  printf("floor %.1f ceil %.1f fabs %.1f\n", floor(-1.5), ceil(1.2), fabs(-3.25));
  printf("atan2 %.6f\n", atan2(1.0, 2.0));
  return 0;
}
