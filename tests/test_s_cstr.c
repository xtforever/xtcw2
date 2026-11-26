#include <stdio.h>
#include <assert.h>
#include <string.h>
#include "mls.h"
#include "conststr.h"

void test_interning() {
    int h1 = s_cstr("Hello");
    int h2 = s_cstr("Hello");
    int h3 = s_cstr("World");
    
    assert(h1 == h2);
    assert(h1 != h3);
    assert(strcmp(CHARP(h1), "Hello") == 0);
    printf("test_interning passed\n");
}

void test_empty() {
    int h1 = s_cstr("");
    int h2 = s_cstr("");
    assert(h1 == h2);
    assert(strcmp(CHARP(h1), "") == 0);
    printf("test_empty passed\n");
}

void test_find() {
    int h1 = s_cstr("FindMe");
    assert(conststr_find_c("FindMe") == h1);
    assert(conststr_find_c("NotThere") == 0);
    assert(conststr_find_c("NotThere") == 0);

    /* m-string and c-string lookups must share the same ordering, otherwise
     * the binary search in conststr_find_c() breaks. */
    int m = s_printf(0, 0, "%s", "Mixed");
    int hm = s_mstr(m);
    m_free(m);
    assert(conststr_find_c("Mixed") == hm);
    assert(s_cstr("Mixed") == hm);
    printf("test_find passed\n");
}

int main() {
    m_init();
    conststr_init();
    test_interning();
    test_empty();
    test_find();
    conststr_free();
    m_destruct();
    printf("All s_cstr tests passed\n");
    return 0;
}
