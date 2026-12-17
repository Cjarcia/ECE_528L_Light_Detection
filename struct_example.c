/**
 * @file struct_example.c
 *
 * @brief Pre-lab Q3: defines a struct with two int members, sets them and prints them.
 *
 * @author Cristian Garcia
 */

#include <stdio.h>

// A point on a 2D grid with two int members
typedef struct
{
    int x;
    int y;
} Point;

int main()
{
    Point p = {12, -7};

    printf("x = %d\n", p.x);
    printf("y = %d\n", p.y);

    // Members can also be changed one at a time
    p.x = 25;
    printf("x after update = %d\n", p.x);

    return 0;
}
