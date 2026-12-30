// luauc in.luau out.bc symbol out.c
#include "Luau/Compiler.h"
#include <fstream>
#include <sstream>
#include <cstdio>
int main(int, char **a) {
    std::ifstream f(a[1], std::ios::binary);
    std::stringstream s;
    s << f.rdbuf();
    Luau::CompileOptions o;
    o.optimizationLevel = 2;
    o.debugLevel = 1;
    std::string b = Luau::compile(s.str(), o);
    if (b.empty() || !b[0]) {
        fprintf(stderr, "%s: %s\n", a[1], b.c_str() + 1);
        return 1;
    }
    std::ofstream(a[2], std::ios::binary) << b;
    FILE *c = fopen(a[4], "w");
    fprintf(c, "const unsigned %s_len = %zu;\nconst unsigned char %s[] = {", a[3], b.size(), a[3]);
    for (unsigned char x : b) fprintf(c, "%u,", x);
    fprintf(c, "};\n");
    fclose(c);
    return 0;
}
