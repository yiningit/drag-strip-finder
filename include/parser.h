#ifndef PARSER_H
#define PARSER_H

#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>

typedef struct {
    uint64_t id;
    double lat;
    double lon;
} Node;

typedef struct {
    uint64_t id;
    int *nodes;
    size_t node_count;
    int oneway;
    int lanes;
} Way;

bool parse_nodes(FILE *fp, Node **out_nodes, size_t *out_count);

void free_ways(Way *ways, size_t count);
bool parse_ways(FILE *fp, Way **out_ways, size_t *out_count);

#endif