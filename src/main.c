#include <stdio.h>
#include <stdlib.h>
#include "parser.h"

int main() {
    Node *all_nodes = NULL;
    size_t all_nodes_size = 0;

    Way *all_ways = NULL;
    size_t all_ways_size = 0;

    FILE *fp = fopen("data/tiny.osm", "r");
    if (fp == NULL) {
        perror("Failed to open file");
        return EXIT_FAILURE;
    }

    bool node_result = parse_nodes(fp, &all_nodes, &all_nodes_size);
    if (!node_result) {
        fprintf(stderr, "parse_nodes() failed!\n");
    } else {
        printf("parse_nodes() succeeded! Created %zu nodes\n", all_nodes_size);
    }
    free(all_nodes);

    rewind(fp);

    bool way_result = parse_ways(fp, &all_ways, &all_ways_size);
    if (!way_result) {
        fprintf(stderr, "parse_ways() failed!\n");
    } else printf("parse_ways() succeeded! Created %zu ways \n", all_ways_size);
    free_ways(all_ways, all_ways_size);

    if (fclose(fp) != 0) {
        perror("Error closing file");
        return EXIT_FAILURE;
    }

    return (node_result && way_result) ? EXIT_SUCCESS : EXIT_FAILURE;
}