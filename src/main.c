#include <stdlib.h>

#include "app.h"

int main(void)
{
    App *app = app_create();
    if (!app)
        return EXIT_FAILURE;

    int r = app_run(app);
    app_destroy(app);

    return r < 0 ? EXIT_FAILURE : EXIT_SUCCESS;
}
