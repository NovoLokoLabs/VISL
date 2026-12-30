#include "src/shared.h"
#include <stddef.h>
#include <stdio.h>
int main() {
    printf("%zu\n", offsetof(struct vm_shared, imp));
}
