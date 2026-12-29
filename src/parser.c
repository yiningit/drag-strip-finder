#include <stdio.h>   // used for size_t
#include <stdbool.h>
#include <string.h>
#include <stdint.h>   // used for uint64_t
#include <stdlib.h>
#include <errno.h>

typedef struct {   // You could put a Node "tag" up here which allows both declaration formats, and allows self-referential pointers
    uint64_t id;   // OSM IDs are 64-bit
    double lat;
    double lon;
} Node;   // this is a "type alias"

typedef struct {
    uint64_t id;

    /* Each way has different (but fixed) number of ordered nodes -> dynamically allocated array */
    uint64_t *node_ids;
    size_t node_count;

    int oneway;   // 1 = forwards, -1 = backwards, 0 = both ways
    int lanes;
} Way;

// Initialisation funcs
static void Node_init(Node* self, uint64_t id, double lat, double lon) {
    self->id = id;   // Note that syntax -> is used when self is a POINTER to the struct object on stack. If self is the struct object, use .
    self->lat = lat;
    self->lon = lon;
}

static void Way_init_id(Way* self, uint64_t id) {
    self->id = id;
}

static void Way_init_nodes(Way *self, uint64_t *node_ids, size_t node_count) {
    if (self->id == 0) {   // Note that uint64_t is default undefined, but creating with {0} allows this check.
        fprintf(stderr, "Warning in Way_init_nodes(): id was not set prior to nodes.\n");
    }
    if (node_count < 2) {
        fprintf(stderr, "Warning in Way_init_nodes(): A way was initialised with less than 2 nodes.\n");
    }
    self->node_ids = node_ids;
    self->node_count = node_count;
}

static void Way_init_tags(Way *self, int oneway, int lanes) {
    if (self->id == 0) {
        fprintf(stderr, "Warning in Way_init_tags(): id was not set prior to tags.\n");
    }
    if (lanes == 0) {
        fprintf(stderr, "Warning in Way_init_tags(): lanes contained an uninitialised value.\n");
    }
    self->oneway = oneway;
    self->lanes = lanes;
}

// Helpers (declare above parse_nodes) use static (restricts scope to this file)
/**
 * Takes an XML string of form <...> or <.../>, returns the substring of the given target attribute.
 * Remember to free result.
 */
static char *get_attribute(const char *xml, const char *target) {
    // Always check parameters
    if (!xml || !target) {
        return NULL;
    }

    const size_t target_len = strlen(target);

    // Start pointer at first whitespace
    const char *p = strchr(xml, ' ');   // Const because only advanced forwards/backwards, never redefined
    if (!p) {
        return NULL;
    }
    p++;

    while (*p) {
        // Jump to start of attribute
        while (*p == ' ' || *p == '\n') {
            p++;
        }
        if (!*p || *p == '>' || (*p == '/' && p[1] == '>')) {   // Reached end of string
            break;
        }

        // Record current attribute
        const char *attr = p;
        while (*p && *p != '=') {
            p++;
        }
        const size_t attr_len = (size_t)(p - attr);

        // Jump to start of value
        if (*p != '=') {
            fprintf(stderr, "Error in get_attribute(): malformed XML input\n");
            return NULL;
        }
        p++;  // Past '='

        // Record quote
        const char quote = *p;
        if (quote != '"' && quote != '\'') {
            fprintf(stderr, "Error in get_attribute(): malformed XML input\n");
            return NULL;
        }
        p++;

        // Record current value
        const char *value = p;
        while (*p && *p != quote) {
            p++;
        }
        if (*p != quote) {
            fprintf(stderr, "Error in get_attribute(): malformed XML input.\n");
            return NULL;
        }
        const size_t value_len = (size_t)(p - value);
        p++;   // Advance pointer past the closing quote
        
        // Compare attribute name with target
        if ((target_len == attr_len) &&
            (strncmp(target, attr, attr_len) == 0)) {
            char *result = malloc(value_len + 1);   // Size of a char is 1
            if (!result) {
                return NULL;
            }

            // Isolate resulting substring
            memcpy(result, value, value_len);   // Like strcpy() but copies exact number of bytes
            result[value_len] = '\0';

            return result;
        }
    }
    return NULL;   // Failed to find target
}

/**
 * Takes an XML way tag and extracts the string value of a target_k into the given string pointer.
 * Returns false if extraction failed or if the given tag was not of target_k.
 */
static bool get_waytag_value(const char *xml, const char *target_k, char **out) {
    if (!xml || !target_k || !out) {
        return false;
    }

    // Get k value
    const char *p = strchr(xml, '=');   // Skip to k
    if (!p) {
        fprintf(stderr, "Error in get_waytag_value(): Failed to find '=' in %s.\n", xml);
        return false;
    }
    p++;
    char quote = *p++;

    const char *k_start = p;
    p = strchr(p, quote);   // Skip to closing quote
    if (!p) {
        fprintf(stderr, "Error in get_waytag_value(): Failed to find closing quote for k in %s.\n", p);
        return false;
    }
    size_t k_len = (size_t)(p - k_start);

    // Compare k value to target_k
    if ((k_len != strlen(target_k)) || (strncmp(target_k, k_start, k_len) != 0)) {
       // printf("Tag was not %s\n", target_k);   // SANITY CHECK
       return false;
    }

    // Get v value
    p = strchr(p, '=');
    if (!p) {
        fprintf(stderr, "Error in get_waytag_value(): Failed to find second '='.\n");
        return false;
    }
    p++;
    quote = *p++;
    const char *v_start = p;
    p = strchr(p, quote);   // Skip to closing quote
    if (!p) {
        fprintf(stderr, "Error in get_waytag_value(): Failed to find closing quote for v.\n");
        return false;
    }
    
    // Isolate resulting substring
    const size_t v_len = (size_t)(p - v_start);
    char *result = malloc(v_len + 1);
    if (!result) {
        fprintf(stderr, "Error in get_waytag_value(): Failed to allocate memory for return value.\n");
        return false;
    }
    memcpy(result, v_start, v_len);
    result[v_len] = '\0';
    
    *out = result;
    return true;
}


static bool parse_u64_attr(const char *xml, const char *name, uint64_t *out) {
    char *s = get_attribute(xml, name);   // Why not const? const would block free(s). Intuitively, const means read-only.
    if (!s) {
        fprintf(stderr, "Error in parse_u64_attr(): get_attribute() failed above.\n");
        return false;
    }
    errno = 0;
    char *e;
    unsigned long long val = strtoull(s, &e, 10);
    
    if (errno != 0 || e == s || *e != '\0') {
        free(s);
        fprintf(stderr, "Error in parse_u64_attr()\n");
        return false;
    }
    free(s);

    *out = (uint64_t)val;
    return true;
}

static bool parse_double_attr(const char *xml, const char *name, double *out) {
    char *s = get_attribute(xml, name);
    if (!s) {
        fprintf(stderr, "Error in parse_double_attr(): get_attribute() failed above.\n");
        return false;
    }

    errno = 0;
    char *e;
    double val = strtod(s, &e);
    
    if (errno != 0 || e == s || *e != '\0') {
        free(s);
        fprintf(stderr, "Error in parse_double_attr()\n");
        return false;
    }
    free(s);

    *out = val;
    return true;
}

static bool parse_int_attr(const char *xml, const char *name, int *out) {
    char *s = get_attribute(xml, name);
    if (!s) {
        fprintf(stderr, "Error in parse_int_attr(): get_attribute() failed above.\n");
        return false;
    }

    errno = 0;
    char *e;
    int val = strtol(s, &e, 10);
    
    if (errno != 0 || e == s || *e != '\0') {
        free(s);
        fprintf(stderr, "Error in parse_int_attr()\n");
        return false;
    }
    free(s);

    *out = val;
    return true;
}

/**
 * Takes a Node's pointer and XML opening tag and initialises its structure object.
 */
static bool xml_to_node(Node *node, const char *xml) {
    if (!node || !xml) {
        return false;
    }

    uint64_t id = 0;
    double lat = 0.0;
    double lon = 0.0;
    
    bool flag = parse_u64_attr(xml, "id", &id) && parse_double_attr(xml, "lat", &lat) && parse_double_attr(xml, "lon", &lon);

    if (flag) {
        Node_init(node, id, lat, lon);
        return true;
    }
    return false;
}

/**
 * Takes a Way's pointer and XML opening tag and initialises its structure object (id only).
 */
static bool xml_to_way(Way *way, const char *xml) {
    if (!way || !xml) {
        return false;
    }

    uint64_t id = 0;

    bool flag = parse_u64_attr(xml, "id", &id);
    if (flag) {
        Way_init_id(way, id);
        return true;
    }
    return false;
}

/**
 * Given a file pointer and Node array, extracts all Node tags and parses them into Nodes. Extracts id, lat, lon.
 * Uses a state machine approach: OUTSIDE_NODE INSIDE_NODE. 
 * Expects out_nodes == NULL and out_count == 0 on initialisation. This is standard for a function responsible for allocating and growing an array.
 * Remember that it asks for the memory address of (the pointer to) out_nodes and out_count because it intends to alter these values.
 */
bool parse_nodes(FILE *fp, Node **out_nodes, size_t *out_count) {
    if (!fp || !out_nodes || ! out_count || *out_nodes != NULL || *out_count != 0) {
        fprintf(stderr, "Error in parse_nodes(): Invalid parameters passed to parse_nodes().\n");
        return false;
    }

    // Prepare out_nodes with initial allocation
    size_t node_capacity = 4;
    size_t node_count = 0;
    Node *nodes = malloc(node_capacity * sizeof(Node));
    if (nodes == NULL) {
        fprintf(stderr, "Error in parse_nodes(): Failed to initialise memory for nodes.\n");
        return false;
    }
    
    // States
    typedef enum {
        STATE_OUTSIDE_NODE = 0,
        STATE_INSIDE_NODE,
    } State;
    State state = 0;
    
    char *tag_buf;
    int tag_len;

    int c;   // fgetc() reads an unsigned char and converts it to an int or EOF/-1 (defined in stdio.h)
    while ((c = fgetc(fp)) != EOF) {
        if (state == STATE_OUTSIDE_NODE) {   
            // Go to INSIDE_NODE on "<node"
            if (c == '<') {
                const char keyword[] = "node";   // Array, but autoconverts "decays" into a pointer-to-first-element in almost all uses
                int is_match = 1;

                // Compare each following character with keyword
                for (int i = 0; keyword[i] != '\0'; i++) {
                    c = fgetc(fp);

                    if (c == EOF) {
                        fprintf(stderr, "Error in parse_nodes: EOF when recognising tag opening.\n");
                        return false;
                    } else if (c != keyword[i]) {
                        is_match = 0;
                        break;
                    }
                }
                if (is_match == 0) {
                    continue;
                }

                // Initialise tag_buf to "<node"
                tag_len = 5;
                tag_buf = malloc(tag_len);
                if (!tag_buf) {
                    fprintf(stderr, "Error in parse_nodes: Failed to initialise opening tag.\n");
                    return false;
                }
                memcpy(tag_buf, "<node", 5);

                state = STATE_INSIDE_NODE;
            }

        } else if (state == STATE_INSIDE_NODE) {
            // Go to OUTSIDE_NODE on > or />.

            // Append c to tag_buf
            tag_len++;
            char *new_buf = realloc(tag_buf, tag_len * sizeof(char));
            if (!new_buf) {   // Check for allocation failure
                fprintf(stderr, "Error in parse_nodes: Failed to allocate more memory for tag_buf.\n");
                free(tag_buf);
                return false;
            }
            tag_buf = new_buf;
            tag_buf[tag_len-1] = c;

            // Check if this is the end of the node tag
            int end_of_tag = 0;
            if (c == '/') {
                c = fgetc(fp);
                if (c == EOF) {
                    fprintf(stderr, "Error in parse_nodes: EOF when checking tag closing.\n");
                    free(tag_buf);
                    return false;
                }
                if (c == '>') {
                    end_of_tag = 1;

                    // Append '>' to tag_buf
                    tag_len++;
                    char *new_buf = realloc(tag_buf, tag_len);
                    if (!new_buf) {
                        fprintf(stderr, "Error in parse_nodes: Failed to allocate more memory for tag_buf.\n");
                        free(tag_buf);
                        return false;
                    }
                    tag_buf = new_buf;
                    tag_buf[tag_len-1] = c;   // CHECK FOR OLD NSTRING USE!!
                }
            } else if (c == '>') {
                end_of_tag = 1;
            }

            // Convert complete node tag to Node object and save
            if (end_of_tag == 1) {
                // Add terminating character
                tag_len++;
                char *new_buf = realloc(tag_buf, tag_len);
                if (!new_buf) {
                    fprintf(stderr, "Error in parse_nodes: Failed to allocate memory for tag_buf's terminating char.\n");
                    free(tag_buf);
                    return false;
                }
                tag_buf = new_buf;
                tag_buf[tag_len-1] = '\0';

                // SANITY CHECK: PRINT COMPLETE NODE TAG TO TERMINAL
                printf("%s\n", tag_buf);

                Node node = {0};

                bool parsed_ok = xml_to_node(&node, tag_buf);
                free(tag_buf);
                if (!parsed_ok) {
                    fprintf(stderr, "Error in parse_nodes: Failed to convert tag_buf to valid Node object.\n");
                    return false;
                }

                // Double out_nodes allocation when full
                if (node_count == node_capacity) {
                    node_capacity *= 2;

                    Node *new_nodes = realloc(nodes, node_capacity * sizeof(Node));   // As always, assign realloc() to a temp pointer first in case it fails!
                    if (new_nodes == NULL) {
                        fprintf(stderr, "Error in parse_nodes(): Failed to double memory for nodes array.\n");
                        free(nodes);   // Prevents leaking previously allocated nodes
                        return false;
                    }
                    nodes = new_nodes;
                }
                nodes[node_count++] = node;

                // Back to OUTSIDE_NODE: search for the next "<node"
                state = STATE_OUTSIDE_NODE;
            }
        }
    }

    // Save the populated nodes and node_count
    *out_nodes = nodes;   // Why? Access the contents of out_nodes (which is the memory address of a NULL) to change it to this array's starting address. The external variable now refers to this array.
    *out_count = node_count;
    return true;
}

/**
 * Safely frees a collection of ways by first freeing each way's collection of node ids.
 */
void free_ways(Way *ways, size_t count) {
    if (!ways) return;
    for (size_t i = 0; i < count; i++) {
        free(ways[i].node_ids);
    }
    free(ways);
}

/**
 * Given a file pointer and a Way array (expects NULL, size 0), extracts all Way tags and parses them into struct objects.
 * Extracts Way's id, associated Nodes (in order), number of lanes, and way direction (if no "oneway" tag, it is both ways).
 * Remember that in order to free out_ways, you'll first have to free each way's collection of node ids: use free_ways()!
 * Notes:
 * - Uses a state machine approach: OUTSIDE_WAY, READING_WAY, INSIDE_WAY, READING_NODE, READING_TAG. 
 * - Has an additional flag to track if it is inside quotes, which renders char-checks (for OUTSIDE_WAY and INSIDE_WAY) impotent.
 */
bool parse_ways(FILE *fp, Way **out_ways, size_t *out_count) {
    if (!fp || !out_ways || !out_count || *out_ways != NULL || *out_count != 0) {
        fprintf(stderr, "Error in parse_ways(): Invalid parameters passed to parse_ways().\n");
        return false;
    }

    // Initialise out_ways
    size_t way_capacity = 4;
    size_t way_count = 0;
    Way *ways = malloc(way_capacity * sizeof(Way));
    if (ways == NULL) {
        fprintf(stderr, "Error in parse_ways(): Failed to initialise memory for ways.\n");
        return false;
    }

    // States
    typedef enum {
        STATE_OUTSIDE_WAY = 0,
        STATE_READING_WAY,
        STATE_INSIDE_WAY,
        STATE_READING_NODE,
        STATE_READING_TAG,
    } State;
    State state = 0;

    int is_inside_quotes = 0;   // 1 is true
    char quote = '\0';

    char *tag_buf = NULL;
    int tag_len;

    Way way = {0};

    size_t node_capacity = 0;
    size_t node_count = 0;
    uint64_t *node_ids = NULL;   // Allocated on first use

    int lanes = 0;
    int oneway = 0;

    int c;
    while ((c = fgetc(fp)) != EOF) {

        // Update quote flag
        if (c == '\'' || c == '"') {
            if (is_inside_quotes == 0) {
                quote = c;
                is_inside_quotes = 1;
            } else if (is_inside_quotes == 1 && c == quote) {
                quote = '\0';
                is_inside_quotes = 0;
            }
        }   

        if (is_inside_quotes == 0) {
            if (state == STATE_OUTSIDE_WAY) {
                // Go to READING_WAY on "<way"
                if (c == '<') {
                    const char keyword[] = "way";
                    int is_match = 1;

                    // Compare each following character with keyword
                    for (int i = 0; keyword[i] != '\0'; i++) {
                        c = fgetc(fp);

                        if (c == EOF) {
                            fprintf(stderr, "Error in parse_ways(): EOF when recognising way opening.\n");
                            goto fail;
                        } else if (c != keyword[i]) {
                            is_match = 0;
                            break;
                        }
                    }

                    if (is_match == 1) {
                        state = STATE_READING_WAY;

                        // Add "<way" to tag_buf
                        tag_len = 4;
                        tag_buf = malloc(tag_len);
                        if (!tag_buf) {
                            fprintf(stderr, "Error in parse_ways(): Failed to intialise memory for tag_buf (way).\n");
                            goto fail;
                        }
                        memcpy(tag_buf, "<way", tag_len);
                    }
                } 
                continue;   // Prevents us from falling into the unattached READING states below.

            } else if (state == STATE_INSIDE_WAY) {
                // Check for <nd, <tag and </way>
                if (c == '<') {
                    const char *keywords[] = {"nd", "tag", "/way>"};   // Why not 2D array here? C doesn't allow making arrays of incomplete types (char[]).
                    int is_match[] = {1, 1, 1};

                    // Compare each following character with keywords until all fail - PRETTY SURE THIS CAN BE STREAMLINED
                    for (int i = 0; keywords[2][i] != '\0'; i++) {
                        c = fgetc(fp);

                        if (c == EOF) {
                            fprintf(stderr, "Error in parse_ways(): EOF when recognising tag opening (inside way).");
                            goto fail;
                        }

                        if (is_match[0] == 1 && i < 2 && c != keywords[0][i]) {
                            is_match[0] = 0;
                        }
                        if (is_match[1] == 1 && i < 3 && c != keywords[1][i]) {
                            is_match[1] = 0;
                        }
                        if (is_match[2] == 1 && c != keywords[2][i]) {
                            is_match[2] = 0;
                        }

                        if (i >= 2 && is_match[0] == 1) {
                            break;   // This check eats the space after <nd
                        }
                        if (i >= 3 && is_match[1] == 1) {
                            break;   // This check eats the space after <tag
                        }
                        if ((is_match[0] + is_match[1] + is_match[2]) == 0) {
                            break;
                        }
                    }
                    
                    // SANITY CHECK: is_match should be at most 1.
                    if ((is_match[0] + is_match[1] + is_match[2]) > 1) {
                        fprintf(stderr, "Error in parse_ways(): Matched an XML element to more than one type (inside way): %d, %d, %d\n", is_match[0], is_match[1], is_match[2]);
                        goto fail;
                    }

                    if (is_match[0] == 1) {
                        state = STATE_READING_NODE;

                        // Initialise tag_buf to "<nd " <- Extra space added because the early exit above eats the space after the tag
                        tag_len = 4;
                        tag_buf = malloc(tag_len);
                        if (!tag_buf) {
                            fprintf(stderr, "Error in parse_ways(): Failed to allocate memory for tag_buf (node).\n");
                            goto fail;
                        }
                        memcpy(tag_buf, "<nd ", tag_len);
                    } else if (is_match[1] == 1) {
                        state = STATE_READING_TAG;

                        // Initialise tag_buf to "<tag "
                        tag_len = 5;
                        tag_buf = malloc(tag_len);
                        if (!tag_buf) {
                            fprintf(stderr, "Error in parse_ways(): Failed to allocate memory for tag_buf (tag).\n");
                            goto fail;
                        }
                        memcpy(tag_buf, "<tag ", tag_len);
                    } else if (is_match[2] == 1) {
                        state = STATE_OUTSIDE_WAY;

                        // Save nodes
                        Way_init_nodes(&ways[way_count-1], node_ids, node_count);
                        node_ids = NULL;
                        node_count = 0;
                        node_capacity = 0;

                        // Save tags
                        Way_init_tags(&ways[way_count-1], oneway, lanes);
                        oneway = 0;
                        lanes = 0;
                    }
                }

                continue;   // Prevent us from falling into READING states (in the case that state changed above).
            }
        }

        // Always read, whether or not we are inside quotes
        // Shared logic across all three read types...
        if (state == STATE_READING_WAY || state == STATE_READING_NODE || state == STATE_READING_TAG) {
            // Append c to tag_buf
            tag_len++;
            char *new_buf = realloc(tag_buf, tag_len);
            if (!new_buf) {
                fprintf(stderr, "Error in parse_ways(): Failed to allocate more memory for tag_buf (shared read).\n");
                goto fail;
            }
            tag_buf = new_buf;
            tag_buf[tag_len-1] = c;

            if (c == '>') {
                // Add terminating character
                tag_len++;
                char *new_buf = realloc (tag_buf, tag_len);
                if (!new_buf) {
                    fprintf(stderr, "Error in parse_ways(): Failed to allocate memory to terminate tag_buf (shared read).\n");
                    goto fail;
                }
                tag_buf = new_buf;
                tag_buf[tag_len-1] = '\0';
            }
        }
        if (state == STATE_READING_WAY && c == '>') {
            state = STATE_INSIDE_WAY;   // Shared but done here to avoid deleting information early

            // SANITY CHECK: PRINT COMPLETE WAY TAG TO TERMINAL
            printf("%s\n", tag_buf);

            // Create and initialise Way object
            bool parsed_ok = xml_to_way(&way, tag_buf);
            free(tag_buf);
            tag_buf = NULL;
            if (!parsed_ok) {
                fprintf(stderr, "Error in parse_ways(): Failed to convert tag_buf to valid Way object.\n");
                goto fail;
            }

            // Add to collection of ways (independent copy)
            if (way_count == way_capacity) {
                way_capacity *= 2;

                Way *new_ways = realloc(ways, way_capacity * sizeof(Way));
                if (new_ways == NULL) {
                    fprintf(stderr, "Error in parse_ways(): Failed to double memory for ways array.");
                    goto fail;
                }
                ways = new_ways;
            }
            ways[way_count++] = way;   // Because way is a regular struct object (Way way, stored on the stack), this is an independent copy. Would not be the case for type Way *way
            way = (Way){0};   // Clear way for safety
        } else if (state == STATE_READING_NODE && c == '>') {
            state = STATE_INSIDE_WAY;

            // SANITY CHECK: completed node tag (inside way)
            printf("Extracting a node id from: %s\n", tag_buf);

            // Add node id to collection of node ids
            uint64_t new_node_id;
            bool parsed_ok = parse_u64_attr(tag_buf, "ref", &new_node_id);
            free(tag_buf);
            tag_buf = NULL;
            if (!parsed_ok) {
                fprintf(stderr, "Error in parse_ways(): Failed to extract id from node tag.\n");
                goto fail;
            }
            
            // Double out node_ids array if capacity reached (also catches a resetted nodes array)
            if (node_count == node_capacity) {
                node_capacity = node_capacity ? node_capacity*2 : 2;
                uint64_t *new_node_ids = realloc(node_ids, node_capacity * sizeof(uint64_t));
                if (!new_node_ids) {
                    fprintf(stderr, "Error in parse_ways(): Failed to double memory (or reinitialise) for node_ids to capacity %zu.\n", node_capacity);
                    goto fail;
                }
                node_ids = new_node_ids;
            }
            node_ids[node_count++] = new_node_id;

        } else if (state == STATE_READING_TAG && c == '>') {
            state = STATE_INSIDE_WAY;

            // printf("Parsing a tag element (inside way): %s\n", tag_buf);   // SANITY CHECK: completed tag inside way

            char *value_str = NULL;
            // Custom logic per tag: lanes, oneway
            if (get_waytag_value(tag_buf, "lanes", &value_str)) {
                if (lanes != 0) {
                    fprintf(stderr, "Error in parse_ways(): Attempted to set the lanes tag more than once.\n");
                    free(value_str);
                    goto fail;
                }

                char *endp;
                lanes = strtol(value_str, &endp, 10);   // Convert safely to int
                if (errno != 0 || endp == value_str || *endp != '\0') {
                    fprintf(stderr, "Error in parse_ways(): Failed to parse lanes value.\n");
                    free(value_str);
                    goto fail;
                }

                printf("Added lanes value for latest way.\n");   // SANITY CHECK
            } else if (get_waytag_value(tag_buf, "oneway", &value_str)) {
                if ((strncmp(value_str, "yes", 3) == 0) || (strncmp(value_str, "1", 1) == 0) || (strncmp(value_str, "true", 4) == 0)) {
                    oneway = 1;
                } else if ((strncmp(value_str, "-1", 2) == 0)) {
                    oneway = -1;
                }
                printf("Added oneway value for latest way.\n");   // SANITY CHECK
            } else {
                // printf("Tag was not a recognised type.\n");  // SANITY CHECK
            }
            free(value_str);   // CHECK FOR ALL MEMORY LEAKS!
            free(tag_buf);
            tag_buf = NULL;
        }
    }

    free(tag_buf);   // Non-NULL if the file ended mid-tag
    free(node_ids);

    // Save the populated ways and way_count
    *out_ways = ways;
    *out_count = way_count;
    return true;

fail:
    free(tag_buf);
    free(node_ids);
    free_ways(ways, way_count);
    return false;
}