#define _POSIX_C_SOURCE 200809L
#include "project/minimidi-proj-file.h"
#include "common/minimidi-log.h"
#include "common/globals.h"

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <yaml.h>


static int grow(void **array, size_t *count, size_t item_size);
static char *resolve_path(const char *project_path, const char *midi_path);
static int parse_sampler(yaml_document_t *, yaml_node_t *, MM_File_Project *, const char *, const char *);

const char *mm_wave_to_str(MM_WaveType type)
{
    switch (type) {
        case MM_WAVE_SQUARE: return "SQUARE";
        case MM_WAVE_TRIANGLE: return "TRIANGLE";
        case MM_WAVE_SIN: return "SIN";
    }
    return "INVALID";
}

bool mm_wave_from_str(const char *text, MM_WaveType *type)
{
    if (!text || !type) return false;
    if (strcmp(text, "SQUARE") == 0) *type = MM_WAVE_SQUARE;
    else if (strcmp(text, "TRIANGLE") == 0) *type = MM_WAVE_TRIANGLE;
    else if (strcmp(text, "SIN") == 0) *type = MM_WAVE_SIN;
    else return false;
    return true;
}

static int fail(const char *path, const char *message)
{
    fprintf(stderr, "%s: %s\n", path ? path : "project", message);
    log_error("%s: %s", path ? path : "project", message);
    return -1;
}

static const char *scalar(const yaml_node_t *node)
{
    return node && node->type == YAML_SCALAR_NODE
        ? (const char *)node->data.scalar.value : NULL;
}

static char *duplicate_scalar(const yaml_node_t *node)
{
    const char *value = scalar(node);
    return value ? strdup(value) : NULL;
}

static int parse_uint(const yaml_node_t *node, unsigned int *value)
{
    const char *text = scalar(node);
    char *end;
    unsigned long parsed;
    if (!text || !*text || *text == '-') return -1;
    errno = 0;
    parsed = strtoul(text, &end, 10);
    if (errno || *end != '\0' || parsed > UINT32_MAX) return -1;
    *value = (unsigned int)parsed;
    return 0;
}

static int parse_gain(const yaml_node_t *node, double *value)
{
    const char *text = scalar(node);
    char *end;
    double parsed;
    if (!text || !*text) return -1;
    errno = 0;
    parsed = strtod(text, &end);
    if (errno || *end != '\0' || !isfinite(parsed)) return -1;
    *value = parsed;
    return 0;
}

static int parse_double_node(const yaml_node_t *node, double *value)
{
    return parse_gain(node, value);
}

void MM_WaveExpr_free(MM_WaveExpr *expression)
{
    size_t i;
    if (!expression) return;
    for (i = 0; i < expression->n_children; i++)
    {
        MM_WaveExpr_free(expression->children[i]);
        if (expression->child_names) free(expression->child_names[i]);
    }
    free(expression->child_names);
    free(expression->children);
    free(expression);
}

static MM_WaveExpr *parse_wave_expr(yaml_document_t *document, yaml_node_t *node,
                                   unsigned int depth)
{
    yaml_node_pair_t *pair;
    MM_WaveExpr *expr = NULL;
    unsigned int seen = 0;
    if (!node || node->type != YAML_MAPPING_NODE || depth > 32) return NULL;
    expr = calloc(1, sizeof(*expr));
    if (!expr) return NULL;
    expr->amplitude = 1.0;
    expr->frequency_multiplier = 1.0;
    expr->split = 0.5;
    for (pair = node->data.mapping.pairs.start; pair < node->data.mapping.pairs.top; pair++) {
        const char *key = scalar(yaml_document_get_node(document, pair->key));
        yaml_node_t *value = yaml_document_get_node(document, pair->value);
        unsigned int bit = 0;
        if (!key) goto error;
        if (strcmp(key, "sum") == 0 || strcmp(key, "multiply") == 0) {
            yaml_node_pair_t *child;
            if (seen != 0 || !value || value->type != YAML_MAPPING_NODE) goto error;
            expr->kind = strcmp(key, "sum") == 0 ? MM_WAVE_EXPR_SUM : MM_WAVE_EXPR_MULTIPLY;
            for (child = value->data.mapping.pairs.start; child < value->data.mapping.pairs.top; child++) {
                MM_WaveExpr *sub;
                char **names;
                if (!scalar(yaml_document_get_node(document, child->key))) goto error;
                sub = parse_wave_expr(document, yaml_document_get_node(document, child->value), depth + 1);
                if (!sub) goto error;
                names = realloc(expr->child_names, (expr->n_children + 1) * sizeof(*names));
                if (!names) { MM_WaveExpr_free(sub); goto error; }
                expr->child_names = names;
                expr->child_names[expr->n_children] = NULL;
                if (grow((void **)&expr->children, &expr->n_children, sizeof(*expr->children)) != 0) {
                    MM_WaveExpr_free(sub); goto error;
                }
                expr->children[expr->n_children - 1] = NULL;
                expr->child_names[expr->n_children - 1] = strdup(scalar(yaml_document_get_node(document, child->key)));
                if (!expr->child_names[expr->n_children - 1]) { MM_WaveExpr_free(sub); goto error; }
                expr->children[expr->n_children - 1] = sub;
            }
            if (!expr->n_children) goto error;
            seen = 1;
            continue;
        }
        if (strcmp(key, "type") == 0) bit = 1u;
        else if (strcmp(key, "amplitude") == 0) bit = 2u;
        else if (strcmp(key, "freq_multiplier") == 0) bit = 4u;
        else if (strcmp(key, "phase") == 0) bit = 8u;
        else if (strcmp(key, "tilt") == 0) bit = 16u;
        else if (strcmp(key, "split") == 0) bit = 32u;
        else if (strcmp(key, "lean") == 0) bit = 64u;
        else goto error;
        if (seen & bit) goto error;
        seen |= bit;
        if (bit == 1u) {
            if (!mm_wave_from_str(scalar(value), &expr->primitive)) goto error;
        } else if (bit == 2u) {
            if (parse_double_node(value, &expr->amplitude) != 0) goto error;
        } else if (bit == 4u) {
            if (parse_double_node(value, &expr->frequency_multiplier) != 0
                || expr->frequency_multiplier < 1 || expr->frequency_multiplier > 64
                || floor(expr->frequency_multiplier) != expr->frequency_multiplier) goto error;
        } else if (bit == 8u) {
            if (parse_double_node(value, &expr->phase) != 0) goto error;
        } else if (bit == 16u) {
            if (parse_double_node(value, &expr->tilt) != 0 || expr->tilt < -1 || expr->tilt > 1) goto error;
        } else if (bit == 32u) {
            if (parse_double_node(value, &expr->split) != 0 || expr->split < 0 || expr->split > 1) goto error;
        } else if (bit == 64u) {
            if (parse_double_node(value, &expr->lean) != 0 || expr->lean < 0 || expr->lean > 1) goto error;
        }
    }
    if (expr->kind != MM_WAVE_EXPR_PRIMITIVE && seen == 1) return expr;
    if ((seen & 15u) != 15u || (seen & 1u) == 0 || expr->kind != MM_WAVE_EXPR_PRIMITIVE
        || ((seen & 16u) && expr->primitive != MM_WAVE_TRIANGLE)
        || ((seen & 32u) && expr->primitive != MM_WAVE_SQUARE)
        || ((seen & 16u) && expr->primitive != MM_WAVE_TRIANGLE)
        || ((seen & 64u) && expr->primitive != MM_WAVE_SQUARE)
        || expr->lean > expr->split) goto error;
    return expr;
error:
    MM_WaveExpr_free(expr);
    return NULL;
}

static MM_File_WaveShape *find_shape(MM_File_Project *project, const char *name)
{
    size_t i;
    for (i = 0; i < project->num_wave_shapes; i++)
        if (strcmp(project->wave_shapes[i].name, name) == 0) return &project->wave_shapes[i];
    return NULL;
}

static bool sampler_name(const MM_File_Project *project, const char *name)
{
    for (size_t i = 0; i < project->num_samplers; i++)
        if (strcmp(project->samplers[i].name, name) == 0) return true;
    return false;
}

static int parse_generators(yaml_document_t *document, yaml_node_t *mapping,
                             MM_File_Project *project, const char *path)
{
    yaml_node_pair_t *pair;
    if (!mapping || mapping->type != YAML_MAPPING_NODE) return fail(path, "generators must be a mapping");
    for (pair = mapping->data.mapping.pairs.start; pair < mapping->data.mapping.pairs.top; pair++) {
        const char *name = scalar(yaml_document_get_node(document, pair->key));
        MM_File_WaveShape *shape;
        if (!name || !*name || mm_wave_from_str(name, &(MM_WaveType){0}) || find_shape(project, name) || sampler_name(project, name))
            return fail(path, "invalid or duplicate generator name");
        yaml_node_t *definition = yaml_document_get_node(document, pair->value);
        bool is_sampler = false;
        if (definition && definition->type == YAML_MAPPING_NODE) {
            for (yaml_node_pair_t *field = definition->data.mapping.pairs.start;
                 field < definition->data.mapping.pairs.top; field++) {
                const char *key = scalar(yaml_document_get_node(document, field->key));
                const char *type = scalar(yaml_document_get_node(document, field->value));
                if (key && type && strcmp(key, "type") == 0 && strcmp(type, "SAMPLER") == 0) {
                    is_sampler = true;
                    break;
                }
            }
        }
        if (is_sampler) {
            if (parse_sampler(document, definition, project, name, path) != 0) return -1;
            continue;
        }
        if (grow((void **)&project->wave_shapes, &project->num_wave_shapes, sizeof(*shape)) != 0)
            return fail(path, "out of memory");
        shape = &project->wave_shapes[project->num_wave_shapes - 1];
        shape->name = strdup(name);
        shape->expression = parse_wave_expr(document, yaml_document_get_node(document, pair->value), 0);
        if (!shape->name || !shape->expression) return fail(path, "invalid wave shape expression");
    }
    return 0;
}

static int parse_bool(const yaml_node_t *node, bool *value)
{
    const char *text = scalar(node);
    if (!text) return -1;
    if (strcasecmp(text, "true") == 0 || strcasecmp(text, "yes") == 0
        || strcmp(text, "1") == 0) *value = true;
    else if (strcasecmp(text, "false") == 0 || strcasecmp(text, "no") == 0
             || strcmp(text, "0") == 0) *value = false;
    else return -1;
    return 0;
}

static int checked_add(uint64_t *total, uint64_t value)
{
    if (UINT64_MAX - *total < value) return -1;
    *total += value;
    return 0;
}

int MM_Proj_File_parse_time(const char *text, unsigned int beats_per_bar,
                            unsigned int ppqn, uint64_t *ticks, double *beats)
{
    const char *cursor = text;
    int previous_unit = -1;
    uint64_t total = 0;

    if (!text || !ticks || !beats || beats_per_bar == 0 || ppqn == 0) return -1;
    if (strcmp(text, "0") == 0) {
        *ticks = 0;
        *beats = 0.0;
        return 0;
    }
    if (!*text) return -1;

    while (*cursor) {
        uint64_t number = 0;
        uint64_t multiplier;
        int unit;
        if (!isdigit((unsigned char)*cursor)) return -1;
        do {
            unsigned int digit = (unsigned int)(*cursor - '0');
            if (number > (UINT64_MAX - digit) / 10) return -1;
            number = number * 10 + digit;
            cursor++;
        } while (isdigit((unsigned char)*cursor));

        if (*cursor == 'B') unit = 0;
        else if (*cursor == 'b') unit = 1;
        else if (*cursor == 't') unit = 2;
        else return -1;
        if (unit <= previous_unit) return -1;
        previous_unit = unit;
        cursor++;

        if (unit == 0) {
            if (beats_per_bar > UINT64_MAX / ppqn) return -1;
            multiplier = (uint64_t)beats_per_bar * ppqn;
        } else if (unit == 1) multiplier = ppqn;
        else multiplier = 1;
        if (number != 0 && multiplier > UINT64_MAX / number) return -1;
        if (checked_add(&total, number * multiplier) != 0) return -1;
    }
    *ticks = total;
    *beats = (double)total / ppqn;
    return 0;
}

static int grow(void **array, size_t *count, size_t item_size)
{
    void *result;
    if (*count == SIZE_MAX || (*count + 1) > SIZE_MAX / item_size) return -1;
    result = realloc(*array, (*count + 1) * item_size);
    if (!result) return -1;
    *array = result;
    memset((char *)result + *count * item_size, 0, item_size);
    (*count)++;
    return 0;
}

static char *resolve_path(const char *project_path, const char *midi_path)
{
    const char *slash;
    size_t directory_length;
    size_t midi_length;
    char *result;
    if (!midi_path) return NULL;
    if (midi_path[0] == '/') return strdup(midi_path);
    slash = strrchr(project_path, '/');
    directory_length = slash ? (size_t)(slash - project_path) : 1;
    midi_length = strlen(midi_path);
    result = malloc(directory_length + 1 + midi_length + 1);
    if (!result) return NULL;
    if (slash) memcpy(result, project_path, directory_length);
    else result[0] = '.';
    result[directory_length] = '/';
    memcpy(result + directory_length + 1, midi_path, midi_length + 1);
    return result;
}

static MM_File_Sample *find_sample(MM_File_Project *project, const char *name)
{
    for (size_t i = 0; i < project->num_samples; i++)
        if (strcmp(project->samples[i].name, name) == 0) return &project->samples[i];
    return NULL;
}

static int parse_samples(yaml_document_t *document, yaml_node_t *mapping,
                         MM_File_Project *project, const char *path)
{
    if (!mapping || mapping->type != YAML_MAPPING_NODE) return fail(path, "samples must be a mapping");
    for (yaml_node_pair_t *pair = mapping->data.mapping.pairs.start;
         pair < mapping->data.mapping.pairs.top; pair++) {
        const char *name = scalar(yaml_document_get_node(document, pair->key));
        yaml_node_t *value = yaml_document_get_node(document, pair->value);
        if (!name || !*name || find_sample(project, name) || !value || value->type != YAML_MAPPING_NODE)
            return fail(path, "invalid or duplicate sample definition");
        if (grow((void **)&project->samples, &project->num_samples, sizeof(*project->samples)))
            return fail(path, "out of memory");
        MM_File_Sample *sample = &project->samples[project->num_samples - 1];
        sample->name = strdup(name);
        if (!sample->name) return fail(path, "out of memory");
        unsigned int seen = 0;
        for (yaml_node_pair_t *field = value->data.mapping.pairs.start;
             field < value->data.mapping.pairs.top; field++) {
            const char *key = scalar(yaml_document_get_node(document, field->key));
            yaml_node_t *node = yaml_document_get_node(document, field->value);
            unsigned int bit;
            double *number = NULL;
            if (!key) return fail(path, "sample keys must be scalars");
            if (strcmp(key, "sample") == 0) bit = 1;
            else if (strcmp(key, "semitones_shift") == 0) { bit = 2; number = &sample->semitones_shift; }
            else if (strcmp(key, "trim_start_ms") == 0) { bit = 4; number = &sample->trim_start_ms; }
            else if (strcmp(key, "trim_end_ms") == 0) { bit = 8; number = &sample->trim_end_ms; }
            else if (strcmp(key, "fade_in_ms") == 0) { bit = 16; number = &sample->fade_in_ms; }
            else if (strcmp(key, "fade_out_ms") == 0) { bit = 32; number = &sample->fade_out_ms; }
            else if (strcmp(key, "fade_curve") == 0) bit = 64;
            else return fail(path, "unknown sample property");
            if (seen & bit) return fail(path, "duplicate sample property");
            seen |= bit;
            if (number) {
                if (parse_gain(node, number) || (bit == 2 ? fabs(*number) > 96 : *number < 0))
                    return fail(path, "invalid sample processing parameter");
            } else if (bit == 1) {
                sample->sample_path = duplicate_scalar(node);
                if (!sample->sample_path || !*sample->sample_path) return fail(path, "sample path required");
            } else {
                const char *curve = scalar(node);
                if (!curve) return fail(path, "invalid fade curve");
                if (strcmp(curve, "LINEAR") == 0) sample->fade_curve = MM_FADE_LINEAR;
                else if (strcmp(curve, "LOG") == 0) sample->fade_curve = MM_FADE_LOG;
                else if (strcmp(curve, "EXP") == 0) sample->fade_curve = MM_FADE_EXP;
                else return fail(path, "invalid fade curve");
            }
        }
        if (!(seen & 1)) return fail(path, "sample path required");
        sample->resolved_sample_path = resolve_path(project->filepath, sample->sample_path);
        if (!sample->resolved_sample_path) return fail(path, "out of memory");
    }
    return 0;
}

static int parse_note(const char *text, uint8_t *note)
{
    static const int offsets[] = {9, 11, 0, 2, 4, 5, 7};
    if (!text || text[0] < 'A' || text[0] > 'G') return -1;
    int pitch = offsets[text[0] - 'A'];
    const char *cursor = text + 1;
    if (*cursor == '#') { pitch++; cursor++; }
    else if (*cursor == 'b') { pitch--; cursor++; }
    if (!isdigit((unsigned char)*cursor) && !(*cursor == '-' && isdigit((unsigned char)cursor[1]))) return -1;
    char *end;
    errno = 0;
    long octave = strtol(cursor, &end, 10);
    if (errno || *end || octave < -1 || octave > 9) return -1;
    long result = (octave + 1) * 12 + pitch;
    if (result < 0 || result > 127) return -1;
    *note = (uint8_t)result;
    return 0;
}

static int parse_sampler(yaml_document_t *document, yaml_node_t *mapping,
                         MM_File_Project *project, const char *name, const char *path)
{
    if (grow((void **)&project->samplers, &project->num_samplers, sizeof(*project->samplers)))
        return fail(path, "out of memory");
    MM_File_Sampler *sampler = &project->samplers[project->num_samplers - 1];
    sampler->name = strdup(name);
    if (!sampler->name) return fail(path, "out of memory");
    unsigned int seen = 0;
    for (yaml_node_pair_t *field = mapping->data.mapping.pairs.start;
         field < mapping->data.mapping.pairs.top; field++) {
        const char *key = scalar(yaml_document_get_node(document, field->key));
        yaml_node_t *node = yaml_document_get_node(document, field->value);
        if (key && strcmp(key, "type") == 0 && !(seen & 1)) {
            const char *type = scalar(node);
            if (!type || strcmp(type, "SAMPLER") != 0) return fail(path, "invalid sampler type");
            seen |= 1;
            continue;
        }
        if (!key || strcmp(key, "sample_map") != 0 || (seen & 2)
            || !node || node->type != YAML_SEQUENCE_NODE) return fail(path, "invalid sampler property");
        seen |= 2;
        for (yaml_node_item_t *item = node->data.sequence.items.start;
             item < node->data.sequence.items.top; item++) {
            yaml_node_t *entry = yaml_document_get_node(document, *item);
            if (!entry || entry->type != YAML_MAPPING_NODE || sampler->n_pads == 128)
                return fail(path, "invalid sampler pad");
            if (grow((void **)&sampler->pads, &sampler->n_pads, sizeof(*sampler->pads)))
                return fail(path, "out of memory");
            MM_File_SampleMap *pad = &sampler->pads[sampler->n_pads - 1];
            pad->gain = 1;
            unsigned int fields = 0;
            for (yaml_node_pair_t *prop = entry->data.mapping.pairs.start;
                 prop < entry->data.mapping.pairs.top; prop++) {
                const char *label = scalar(yaml_document_get_node(document, prop->key));
                yaml_node_t *value = yaml_document_get_node(document, prop->value);
                const char *text = scalar(value);
                unsigned int bit;
                if (!label) return fail(path, "invalid pad property");
                if (strcmp(label, "note") == 0) bit = 1;
                else if (strcmp(label, "sample") == 0) bit = 2;
                else if (strcmp(label, "mpc_mode_keybind") == 0) bit = 4;
                else if (strcmp(label, "gain") == 0) bit = 8;
                else return fail(path, "unknown pad property");
                if (fields & bit) return fail(path, "duplicate pad property");
                fields |= bit;
                if (bit == 1) {
                    if (parse_note(text, &pad->note)) return fail(path, "invalid MIDI note (use C4 = 60)");
                } else if (bit == 2) {
                    if (!text || !find_sample(project, text)) return fail(path, "unknown pad sample");
                    pad->sample_name = strdup(text);
                    if (!pad->sample_name) return fail(path, "out of memory");
                } else if (bit == 4) {
                    if (!text || strlen(text) != 1 || text[0] < 33 || text[0] > 126)
                        return fail(path, "pad binding must be one printable ASCII character");
                    pad->keybind = text[0];
                } else if (parse_gain(value, &pad->gain) || pad->gain < 0 || pad->gain > 1)
                    return fail(path, "pad gain must be between 0 and 1");
            }
            if ((fields & 7) != 7) return fail(path, "pad requires note, sample, and mpc_mode_keybind");
            for (size_t i = 0; i + 1 < sampler->n_pads; i++)
                if (sampler->pads[i].note == pad->note || sampler->pads[i].keybind == pad->keybind)
                    return fail(path, "duplicate sampler note or binding");
        }
    }
    if (seen != 3 || !sampler->n_pads) return fail(path, "sampler requires a nonempty sample_map");
    return 0;
}

static MM_File_TrackConfig *find_config(MM_File_Song *song, const char *name)
{
    size_t i;
    for (i = 0; i < song->num_track_configs; i++)
        if (strcmp(song->track_configs[i].name, name) == 0)
            return &song->track_configs[i];
    return NULL;
}

static int parse_track_configs(yaml_document_t *document, yaml_node_t *mapping,
                               MM_File_Song *song, const char *path)
{
    yaml_node_pair_t *pair;
    if (!mapping || mapping->type != YAML_MAPPING_NODE)
        return fail(path, "track_config must be a mapping");
    for (pair = mapping->data.mapping.pairs.start;
         pair < mapping->data.mapping.pairs.top; pair++) {
        const char *name = scalar(yaml_document_get_node(document, pair->key));
        yaml_node_t *value = yaml_document_get_node(document, pair->value);
        MM_File_TrackConfig *config;
        yaml_node_pair_t *field;
        bool saw_wave = false, saw_gain = false;
        if (!name || !*name || !value || value->type != YAML_MAPPING_NODE)
            return fail(path, "each track_config entry must be a named mapping");
        if (find_config(song, name)) return fail(path, "duplicate track name");
        if (song->num_track_configs >= MM_MAX_TRACKS)
            return fail(path, "song exceeds the four-track limit");
        if (grow((void **)&song->track_configs, &song->num_track_configs,
                 sizeof(*song->track_configs)) != 0) return fail(path, "out of memory");
        config = &song->track_configs[song->num_track_configs - 1];
        config->name = strdup(name);
        if (!config->name) return fail(path, "out of memory");
        for (field = value->data.mapping.pairs.start;
             field < value->data.mapping.pairs.top; field++) {
            const char *key = scalar(yaml_document_get_node(document, field->key));
            yaml_node_t *node = yaml_document_get_node(document, field->value);
            if (!key) return fail(path, "track_config keys must be scalars");
            if (strcmp(key, "generator") == 0 || strcmp(key, "wave") == 0 || strcmp(key, "wave_type") == 0) {
                const char *wave = scalar(node);
                if (saw_wave || !wave || !*wave)
                    return fail(path, "invalid or duplicate track wave");
                if (!mm_wave_from_str(wave, &config->wave)) {
                    config->wave_name = strdup(wave);
                    if (!config->wave_name) return fail(path, "out of memory");
                }
                saw_wave = true;
            } else if (strcmp(key, "gain") == 0) {
                if (saw_gain || parse_gain(node, &config->gain) != 0
                    || config->gain < 0.0 || config->gain > 1.0)
                    return fail(path, "track gain must be between 0 and 1");
                saw_gain = true;
            } else return fail(path, "unknown track_config property");
        }
        if (!saw_wave) config->wave = MM_WAVE_SQUARE;
        if (!saw_gain) config->gain = 1.0;
    }
    return 0;
}

static int parse_assignment(yaml_document_t *document, yaml_node_t *mapping,
                            MM_File_Sequence_Track *track,
                            MM_File_Project *project, MM_File_Song *song, const char *path)
{
    MM_File_Sequence_Track_Midi_Assignment *assignment;
    yaml_node_pair_t *field;
    bool saw_midi = false, saw_start = false, saw_loop = false, saw_length = false;
    if (!mapping || mapping->type != YAML_MAPPING_NODE)
        return fail(path, "MIDI assignment must be a mapping");
    if (grow((void **)&track->assignments, &track->num_assignments,
             sizeof(*track->assignments)) != 0) return fail(path, "out of memory");
    assignment = &track->assignments[track->num_assignments - 1];
    for (field = mapping->data.mapping.pairs.start;
         field < mapping->data.mapping.pairs.top; field++) {
        const char *key = scalar(yaml_document_get_node(document, field->key));
        yaml_node_t *node = yaml_document_get_node(document, field->value);
        if (!key) return fail(path, "assignment keys must be scalars");
        if (strcmp(key, "midi") == 0) {
            if (saw_midi || !(assignment->midi_path = duplicate_scalar(node))
                || !*assignment->midi_path) return fail(path, "assignment midi must be a path");
            saw_midi = true;
        } else if (strcmp(key, "start") == 0) {
            if (saw_start || !(assignment->start = duplicate_scalar(node)))
                return fail(path, "assignment start must be a time string");
            saw_start = true;
        } else if (strcmp(key, "loop") == 0) {
            if (saw_loop || parse_bool(node, &assignment->loop) != 0)
                return fail(path, "assignment loop must be boolean");
            saw_loop = true;
        } else if (strcmp(key, "length") == 0) {
            if (saw_length || !(assignment->length = duplicate_scalar(node)))
                return fail(path, "assignment length must be a time string");
            assignment->has_length = true;
            saw_length = true;
        } else return fail(path, "unknown assignment property");
    }
    if (!saw_midi) return fail(path, "assignment midi is required");
    if (!assignment->start && !(assignment->start = strdup("0"))) return fail(path, "out of memory");
    if (MM_Proj_File_parse_time(assignment->start, song->beat_per_bar,
                                project->ppqn, &assignment->start_ticks,
                                &assignment->start_beats) != 0)
        return fail(path, "invalid assignment start");
    if (assignment->has_length
        && (MM_Proj_File_parse_time(assignment->length, song->beat_per_bar,
                                    project->ppqn, &assignment->length_ticks,
                                    &assignment->length_beats) != 0
            || assignment->length_ticks == 0))
        return fail(path, "assignment length must be a positive time");
    assignment->resolved_midi_path = resolve_path(project->filepath, assignment->midi_path);
    if (!assignment->resolved_midi_path) return fail(path, "out of memory");
    return 0;
}

static int parse_sequence_tracks(yaml_document_t *document, yaml_node_t *mapping,
                                 MM_File_Sequence *sequence,
                                 MM_File_Project *project, MM_File_Song *song, const char *path)
{
    yaml_node_pair_t *pair;
    if (!mapping || mapping->type != YAML_MAPPING_NODE)
        return fail(path, "sequence tracks must be a mapping");
    for (pair = mapping->data.mapping.pairs.start;
         pair < mapping->data.mapping.pairs.top; pair++) {
        const char *name = scalar(yaml_document_get_node(document, pair->key));
        yaml_node_t *items = yaml_document_get_node(document, pair->value);
        MM_File_Sequence_Track *track;
        yaml_node_item_t *item;
        size_t i;
        if (!name || !*name || !items || items->type != YAML_SEQUENCE_NODE)
            return fail(path, "sequence track must contain an assignment list");
        for (i = 0; i < sequence->num_tracks; i++)
            if (strcmp(sequence->tracks[i].track_name, name) == 0)
                return fail(path, "duplicate track in sequence");
        if (grow((void **)&sequence->tracks, &sequence->num_tracks,
                 sizeof(*sequence->tracks)) != 0) return fail(path, "out of memory");
        track = &sequence->tracks[sequence->num_tracks - 1];
        track->track_name = strdup(name);
        track->config = find_config(song, name);
        if (!track->track_name || !track->config)
            return fail(path, "sequence references an unknown track");
        for (item = items->data.sequence.items.start;
             item < items->data.sequence.items.top; item++)
            if (parse_assignment(document, yaml_document_get_node(document, *item),
                                 track, project, song, path) != 0) return -1;

    }
    return 0;
}

static int parse_sequences(yaml_document_t *document, yaml_node_t *items,
                           MM_File_Project *project, MM_File_Song *song, const char *path)
{
    yaml_node_item_t *item;
    if (!items || items->type != YAML_SEQUENCE_NODE)
        return fail(path, "sequence must be a list");
    for (item = items->data.sequence.items.start;
         item < items->data.sequence.items.top; item++) {
        yaml_node_t *mapping = yaml_document_get_node(document, *item);
        MM_File_Sequence *sequence;
        yaml_node_pair_t *field;
        bool saw_name = false, saw_length = false, saw_repeats = false, saw_tracks = false;
        if (!mapping || mapping->type != YAML_MAPPING_NODE)
            return fail(path, "each sequence must be a mapping");
        if (grow((void **)&song->sequences, &song->num_sequences,
                 sizeof(*song->sequences)) != 0) return fail(path, "out of memory");
        sequence = &song->sequences[song->num_sequences - 1];
        sequence->n_repeats = 1;
        for (field = mapping->data.mapping.pairs.start;
             field < mapping->data.mapping.pairs.top; field++) {
            const char *key = scalar(yaml_document_get_node(document, field->key));
            yaml_node_t *node = yaml_document_get_node(document, field->value);
            if (!key) return fail(path, "sequence keys must be scalars");
            if (strcmp(key, "name") == 0) {
                if (saw_name || !(sequence->name = duplicate_scalar(node)) || !*sequence->name)
                    return fail(path, "sequence name is required");
                saw_name = true;
            } else if (strcmp(key, "length") == 0) {
                if (saw_length || !(sequence->length = duplicate_scalar(node)))
                    return fail(path, "sequence length must be a time string");
                saw_length = true;
            } else if (strcmp(key, "n_repeats") == 0 || strcmp(key, "loop") == 0) {
                if (saw_repeats || parse_uint(node, &sequence->n_repeats) != 0)
                    return fail(path, "invalid or duplicate sequence n_repeats");
                saw_repeats = true;
            } else if (strcmp(key, "tracks") == 0) {
                if (saw_tracks || parse_sequence_tracks(document, node, sequence,
                                                        project, song, path) != 0) return -1;
                saw_tracks = true;
            } else return fail(path, "unknown sequence property");
        }
        if (!saw_name || !saw_length || !saw_tracks)
            return fail(path, "sequence requires name, length, and tracks");
        {
            size_t previous;
            for (previous = 0; previous + 1 < song->num_sequences; previous++)
                if (strcmp(song->sequences[previous].name, sequence->name) == 0)
                    return fail(path, "duplicate sequence name");
        }
        if (MM_Proj_File_parse_time(sequence->length, song->beat_per_bar,
                                    project->ppqn, &sequence->length_ticks,
                                    &sequence->length_beats) != 0
            || sequence->length_ticks == 0)
            return fail(path, "sequence length must be a positive time");
    }
    return 0;
}

static int parse_songs(yaml_document_t *document, yaml_node_t *mapping,
                       MM_File_Project *project, const char *path)
{
    yaml_node_pair_t *pair;
    if (!mapping || mapping->type != YAML_MAPPING_NODE)
        return fail(path, "songs must be a nonempty mapping");
    for (pair = mapping->data.mapping.pairs.start;
         pair < mapping->data.mapping.pairs.top; pair++) {
        const char *id = scalar(yaml_document_get_node(document, pair->key));
        yaml_node_t *node = yaml_document_get_node(document, pair->value);
        yaml_node_t *configs = NULL, *sequences = NULL;
        yaml_node_pair_t *field;
        MM_File_Song *song;
        unsigned int seen = 0;
        if (!id || !*id || !node || node->type != YAML_MAPPING_NODE)
            return fail(path, "each song must be a named mapping");
        for (size_t i = 0; i < project->num_songs; i++)
            if (strcmp(project->songs[i].id, id) == 0)
                return fail(path, "duplicate song ID");
        if (grow((void **)&project->songs, &project->num_songs,
                 sizeof(*project->songs)) != 0) return fail(path, "out of memory");
        song = &project->songs[project->num_songs - 1];
        song->id = strdup(id);
        if (!song->id) return fail(path, "out of memory");
        for (field = node->data.mapping.pairs.start;
             field < node->data.mapping.pairs.top; field++) {
            const char *key = scalar(yaml_document_get_node(document, field->key));
            yaml_node_t *value = yaml_document_get_node(document, field->value);
            unsigned int bit;
            if (!key) return fail(path, "song keys must be scalars");
            if (strcmp(key, "name") == 0) bit = 1u << 0;
            else if (strcmp(key, "tempo") == 0) bit = 1u << 1;
            else if (strcmp(key, "beat_per_bar") == 0) bit = 1u << 2;
            else if (strcmp(key, "track_config") == 0) bit = 1u << 3;
            else if (strcmp(key, "sequences") == 0) bit = 1u << 4;
            else return fail(path, "unknown song property");
            if (seen & bit) return fail(path, "duplicate song property");
            seen |= bit;
            if (bit == (1u << 0)) song->name = duplicate_scalar(value);
            else if (bit == (1u << 1) && parse_uint(value, &song->tempo) != 0)
                return fail(path, "invalid song tempo");
            else if (bit == (1u << 2) && parse_uint(value, &song->beat_per_bar) != 0)
                return fail(path, "invalid song beat_per_bar");
            else if (bit == (1u << 3)) configs = value;
            else if (bit == (1u << 4)) sequences = value;
        }
        if (seen != 0x1f || !song->name || !*song->name)
            return fail(path, "song requires name, tempo, beat_per_bar, track_config, and sequences");
        if (!song->tempo || song->tempo > 500 || !song->beat_per_bar || song->beat_per_bar > 32)
            return fail(path, "song tempo/time signature is out of range");
        if (parse_track_configs(document, configs, song, path) != 0
            || parse_sequences(document, sequences, project, song, path) != 0) return -1;
        if (!song->num_track_configs || !song->num_sequences)
            return fail(path, "song requires at least one track and sequence");
        for (size_t i = 0; i < song->num_track_configs; i++) {
            const char *name = song->track_configs[i].wave_name;
            if (name && !find_shape(project, name) && !sampler_name(project, name))
                return fail(path, "track references an undefined generator");
        }
    }
    return project->num_songs ? 0 : fail(path, "songs must not be empty");
}

int MM_Proj_File_read(const char *filepath, MM_File_Project *project)
{
    FILE *stream = NULL;
    yaml_parser_t parser;
    yaml_document_t document;
    yaml_node_t *root;
    yaml_node_t *songs_node = NULL, *generators_node = NULL, *samples_node = NULL;
    yaml_node_pair_t *pair;
    bool parser_ready = false, document_ready = false;
    unsigned int seen = 0;
    int result = -1;

    if (!filepath || !project) return -1;
    memset(project, 0, sizeof(*project));
    project->filepath = strdup(filepath);
    if (!project->filepath) return fail(filepath, "out of memory");
    stream = fopen(filepath, "rb");
    if (!stream) { fail(filepath, strerror(errno)); goto done; }
    if (!yaml_parser_initialize(&parser)) { fail(filepath, "cannot initialize YAML parser"); goto done; }
    parser_ready = true;
    yaml_parser_set_input_file(&parser, stream);
    if (!yaml_parser_load(&parser, &document)) {
        fail(filepath, parser.problem ? parser.problem : "invalid YAML");
        goto done;
    }
    document_ready = true;
    root = yaml_document_get_root_node(&document);
    if (!root || root->type != YAML_MAPPING_NODE) { fail(filepath, "root must be a mapping"); goto done; }

    for (pair = root->data.mapping.pairs.start; pair < root->data.mapping.pairs.top; pair++) {
        const char *key = scalar(yaml_document_get_node(&document, pair->key));
        yaml_node_t *node = yaml_document_get_node(&document, pair->value);
        unsigned int bit;
        if (!key) { fail(filepath, "project keys must be scalars"); goto done; }
        if (strcmp(key, "name") == 0) bit = 1u << 0;
        else if (strcmp(key, "sample_rate") == 0) bit = 1u << 1;
        else if (strcmp(key, "ppqn") == 0) bit = 1u << 2;
        else if (strcmp(key, "songs") == 0) bit = 1u << 3;
        else if (strcmp(key, "wave_shapes") == 0 || strcmp(key, "generators") == 0) bit = 1u << 4;
        else if (strcmp(key, "samples") == 0) bit = 1u << 5;
        else { fail(filepath, "unknown project property"); goto done; }
        if (seen & bit) { fail(filepath, "duplicate project property"); goto done; }
        seen |= bit;
        if (bit == (1u << 0)) project->name = duplicate_scalar(node);
        else if (bit == (1u << 1) && parse_uint(node, &project->sample_rate) != 0) goto invalid_scalar;
        else if (bit == (1u << 2) && parse_uint(node, &project->ppqn) != 0) goto invalid_scalar;
        else if (bit == (1u << 3)) songs_node = node;
        else if (bit == (1u << 4)) generators_node = node;
        else if (bit == (1u << 5)) samples_node = node;
        continue;
invalid_scalar:
        fail(filepath, "invalid numeric project property"); goto done;
    }
    if ((seen & 0x0f) != 0x0f || !project->name || !*project->name)
        { fail(filepath, "name, sample_rate, ppqn, and songs are required"); goto done; }
    if (project->sample_rate < 8000 || project->sample_rate > 384000
        || project->ppqn == 0 || project->ppqn > 32767)
        { fail(filepath, "project rate/PPQN is out of range"); goto done; }
    if ((samples_node && parse_samples(&document, samples_node, project, filepath) != 0)
        || (generators_node && parse_generators(&document, generators_node, project, filepath) != 0)
        || parse_songs(&document, songs_node, project, filepath) != 0) goto done;
    result = 0;

done:
    if (document_ready) yaml_document_delete(&document);
    if (parser_ready) yaml_parser_delete(&parser);
    if (stream) fclose(stream);
    if (result != 0) MM_Proj_File_free(project);
    return result;
}

static void free_song(MM_File_Song *song)
{
    size_t i, j, k;
    free(song->id);
    free(song->name);
    for (i = 0; i < song->num_track_configs; i++) {
        free(song->track_configs[i].name);
        free(song->track_configs[i].wave_name);
    }
    free(song->track_configs);
    for (i = 0; i < song->num_sequences; i++) {
        MM_File_Sequence *sequence = &song->sequences[i];
        free(sequence->name);
        free(sequence->length);
        for (j = 0; j < sequence->num_tracks; j++) {
            MM_File_Sequence_Track *track = &sequence->tracks[j];
            free(track->track_name);
            for (k = 0; k < track->num_assignments; k++) {
                MM_File_Sequence_Track_Midi_Assignment *assignment = &track->assignments[k];
                free(assignment->midi_path);
                free(assignment->resolved_midi_path);
                free(assignment->start);
                free(assignment->length);
            }
            free(track->assignments);
        }
        free(sequence->tracks);
    }
    free(song->sequences);
}

void MM_Proj_File_free(MM_File_Project *project)
{
    if (!project) return;
    free(project->name);
    free(project->filepath);
    for (size_t i = 0; i < project->num_songs; i++) free_song(&project->songs[i]);
    free(project->songs);
    for (size_t i = 0; i < project->num_wave_shapes; i++) {
        free(project->wave_shapes[i].name);
        MM_WaveExpr_free(project->wave_shapes[i].expression);
    }
    free(project->wave_shapes);
    for (size_t i = 0; i < project->num_samples; i++) {
        free(project->samples[i].name);
        free(project->samples[i].sample_path);
        free(project->samples[i].resolved_sample_path);
    }
    free(project->samples);
    for (size_t i = 0; i < project->num_samplers; i++) {
        free(project->samplers[i].name);
        for (size_t j = 0; j < project->samplers[i].n_pads; j++)
            free(project->samplers[i].pads[j].sample_name);
        free(project->samplers[i].pads);
    }
    free(project->samplers);
    memset(project, 0, sizeof(*project));
}

static int emit_scalar(yaml_emitter_t *emitter, const char *value,
                       yaml_scalar_style_t style)
{
    yaml_event_t event;
    if (!value || !yaml_scalar_event_initialize(&event, NULL, NULL,
            (yaml_char_t *)value, (int)strlen(value), 1, 1, style)) return 0;
    return yaml_emitter_emit(emitter, &event);
}

static int emit_pair(yaml_emitter_t *emitter, const char *key, const char *value)
{
    return emit_scalar(emitter, key, YAML_PLAIN_SCALAR_STYLE)
        && emit_scalar(emitter, value, YAML_DOUBLE_QUOTED_SCALAR_STYLE);
}

static int emit_mapping(yaml_emitter_t *emitter, bool start)
{
    yaml_event_t event;
    if (start) {
        if (!yaml_mapping_start_event_initialize(&event, NULL, NULL, 1,
                                                  YAML_BLOCK_MAPPING_STYLE)) return 0;
    } else if (!yaml_mapping_end_event_initialize(&event)) return 0;
    return yaml_emitter_emit(emitter, &event);
}

static int emit_sequence(yaml_emitter_t *emitter, bool start)
{
    yaml_event_t event;
    if (start) {
        if (!yaml_sequence_start_event_initialize(&event, NULL, NULL, 1,
                                                   YAML_BLOCK_SEQUENCE_STYLE)) return 0;
    } else if (!yaml_sequence_end_event_initialize(&event)) return 0;
    return yaml_emitter_emit(emitter, &event);
}

static int emit_number(yaml_emitter_t *emitter, double value)
{
    char number[64];
    snprintf(number, sizeof(number), "%.17g", value);
    return emit_scalar(emitter, number, YAML_PLAIN_SCALAR_STYLE);
}

static int emit_wave_expr(yaml_emitter_t *emitter, const MM_WaveExpr *expr)
{
    size_t i;
    if (expr->kind != MM_WAVE_EXPR_PRIMITIVE) {
        if (!emit_mapping(emitter, true)
            || !emit_scalar(emitter, expr->kind == MM_WAVE_EXPR_SUM ? "sum" : "multiply", YAML_PLAIN_SCALAR_STYLE)
            || !emit_mapping(emitter, true)) return 0;
        for (i = 0; i < expr->n_children; i++) {
            if (!emit_scalar(emitter, expr->child_names[i], YAML_PLAIN_SCALAR_STYLE)
                || !emit_wave_expr(emitter, expr->children[i])) return 0;
        }
        return emit_mapping(emitter, false) && emit_mapping(emitter, false);
    }
    if (!emit_mapping(emitter, true)
        || !emit_pair(emitter, "type", mm_wave_to_str(expr->primitive))
        || !emit_scalar(emitter, "amplitude", YAML_PLAIN_SCALAR_STYLE) || !emit_number(emitter, expr->amplitude)
        || !emit_scalar(emitter, "freq_multiplier", YAML_PLAIN_SCALAR_STYLE) || !emit_number(emitter, expr->frequency_multiplier)
        || !emit_scalar(emitter, "phase", YAML_PLAIN_SCALAR_STYLE) || !emit_number(emitter, expr->phase)) return 0;
    if (expr->primitive == MM_WAVE_TRIANGLE && expr->tilt != 0.0) {
        if (!emit_scalar(emitter, "tilt", YAML_PLAIN_SCALAR_STYLE) || !emit_number(emitter, expr->tilt)) return 0;
    }
    if (expr->primitive == MM_WAVE_SQUARE) {
        if ((expr->split != 0.5 && (!emit_scalar(emitter, "split", YAML_PLAIN_SCALAR_STYLE) || !emit_number(emitter, expr->split)))
            || (expr->lean != 0.0 && (!emit_scalar(emitter, "lean", YAML_PLAIN_SCALAR_STYLE) || !emit_number(emitter, expr->lean)))) return 0;
    }
    return emit_mapping(emitter, false);
}

int MM_Proj_File_write(const MM_File_Project *project, const char *filepath)
{
    FILE *stream;
    yaml_emitter_t emitter;
    yaml_event_t event;
    char number[64];
    size_t i, j, k, song_index;
    int ok = 1;
    if (!project || !filepath) return -1;
    stream = fopen(filepath, "wb");
    if (!stream) return fail(filepath, strerror(errno));
    if (!yaml_emitter_initialize(&emitter)) { fclose(stream); return -1; }
    yaml_emitter_set_output_file(&emitter, stream);
#define EMIT(expression) do { if (ok && !(expression)) ok = 0; } while (0)
    EMIT(yaml_stream_start_event_initialize(&event, YAML_UTF8_ENCODING)
         && yaml_emitter_emit(&emitter, &event));
    EMIT(yaml_document_start_event_initialize(&event, NULL, NULL, NULL, 0)
         && yaml_emitter_emit(&emitter, &event));
    EMIT(emit_mapping(&emitter, true));
    EMIT(emit_pair(&emitter, "name", project->name));
    snprintf(number, sizeof(number), "%u", project->sample_rate); EMIT(emit_pair(&emitter, "sample_rate", number));
    snprintf(number, sizeof(number), "%u", project->ppqn); EMIT(emit_pair(&emitter, "ppqn", number));
    if (project->num_samples) {
        EMIT(emit_scalar(&emitter, "samples", YAML_PLAIN_SCALAR_STYLE));
        EMIT(emit_mapping(&emitter, true));
        for (i = 0; i < project->num_samples; i++) {
            const MM_File_Sample *sample = &project->samples[i];
            EMIT(emit_scalar(&emitter, sample->name, YAML_DOUBLE_QUOTED_SCALAR_STYLE));
            EMIT(emit_mapping(&emitter, true));
            EMIT(emit_pair(&emitter, "sample", sample->sample_path));
            const char *keys[] = {"semitones_shift", "trim_start_ms", "trim_end_ms", "fade_in_ms", "fade_out_ms"};
            double values[] = {sample->semitones_shift, sample->trim_start_ms, sample->trim_end_ms,
                               sample->fade_in_ms, sample->fade_out_ms};
            for (size_t j = 0; j < 5; j++) {
                snprintf(number, sizeof(number), "%.17g", values[j]);
                EMIT(emit_pair(&emitter, keys[j], number));
            }
            EMIT(emit_pair(&emitter, "fade_curve", sample->fade_curve == MM_FADE_LOG ? "LOG"
                : sample->fade_curve == MM_FADE_EXP ? "EXP" : "LINEAR"));
            EMIT(emit_mapping(&emitter, false));
        }
        EMIT(emit_mapping(&emitter, false));
    }
    if (project->num_wave_shapes || project->num_samplers) {
        EMIT(emit_scalar(&emitter, "generators", YAML_PLAIN_SCALAR_STYLE));
        EMIT(emit_mapping(&emitter, true));
        for (i = 0; i < project->num_wave_shapes; i++) {
            EMIT(emit_scalar(&emitter, project->wave_shapes[i].name, YAML_PLAIN_SCALAR_STYLE));
            EMIT(emit_wave_expr(&emitter, project->wave_shapes[i].expression));
        }
        for (i = 0; i < project->num_samplers; i++) {
            const MM_File_Sampler *sampler = &project->samplers[i];
            EMIT(emit_scalar(&emitter, sampler->name, YAML_DOUBLE_QUOTED_SCALAR_STYLE));
            EMIT(emit_mapping(&emitter, true));
            EMIT(emit_pair(&emitter, "type", "SAMPLER"));
            EMIT(emit_scalar(&emitter, "sample_map", YAML_PLAIN_SCALAR_STYLE));
            EMIT(emit_sequence(&emitter, true));
            for (size_t j = 0; j < sampler->n_pads; j++) {
                const MM_File_SampleMap *pad = &sampler->pads[j];
                static const char *notes[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
                char note[16], binding[] = {pad->keybind, 0};
                snprintf(note, sizeof(note), "%s%d", notes[pad->note % 12], (int)pad->note / 12 - 1);
                EMIT(emit_mapping(&emitter, true));
                EMIT(emit_pair(&emitter, "note", note));
                EMIT(emit_pair(&emitter, "sample", pad->sample_name));
                EMIT(emit_pair(&emitter, "mpc_mode_keybind", binding));
                snprintf(number, sizeof(number), "%.17g", pad->gain);
                EMIT(emit_pair(&emitter, "gain", number));
                EMIT(emit_mapping(&emitter, false));
            }
            EMIT(emit_sequence(&emitter, false));
            EMIT(emit_mapping(&emitter, false));
        }
        EMIT(emit_mapping(&emitter, false));
    }
    EMIT(emit_scalar(&emitter, "songs", YAML_PLAIN_SCALAR_STYLE));
    EMIT(emit_mapping(&emitter, true));
    for (song_index = 0; song_index < project->num_songs; song_index++) {
        const MM_File_Song *song = &project->songs[song_index];
        EMIT(emit_scalar(&emitter, song->id, YAML_DOUBLE_QUOTED_SCALAR_STYLE));
        EMIT(emit_mapping(&emitter, true));
        EMIT(emit_pair(&emitter, "name", song->name));
        snprintf(number, sizeof(number), "%u", song->tempo); EMIT(emit_pair(&emitter, "tempo", number));
        snprintf(number, sizeof(number), "%u", song->beat_per_bar); EMIT(emit_pair(&emitter, "beat_per_bar", number));
        EMIT(emit_scalar(&emitter, "track_config", YAML_PLAIN_SCALAR_STYLE));
        EMIT(emit_mapping(&emitter, true));
        for (i = 0; i < song->num_track_configs; i++) {
            const MM_File_TrackConfig *config = &song->track_configs[i];
            EMIT(emit_scalar(&emitter, config->name, YAML_PLAIN_SCALAR_STYLE));
            EMIT(emit_mapping(&emitter, true));
            EMIT(emit_pair(&emitter, "generator", config->wave_name ? config->wave_name : mm_wave_to_str(config->wave)));
            snprintf(number, sizeof(number), "%.17g", config->gain); EMIT(emit_pair(&emitter, "gain", number));
            EMIT(emit_mapping(&emitter, false));
        }
        EMIT(emit_mapping(&emitter, false));
        EMIT(emit_scalar(&emitter, "sequences", YAML_PLAIN_SCALAR_STYLE));
        EMIT(emit_sequence(&emitter, true));
        for (i = 0; i < song->num_sequences; i++) {
            const MM_File_Sequence *sequence = &song->sequences[i];
            EMIT(emit_mapping(&emitter, true));
            EMIT(emit_pair(&emitter, "name", sequence->name));
            EMIT(emit_pair(&emitter, "length", sequence->length));
            snprintf(number, sizeof(number), "%u", sequence->n_repeats); EMIT(emit_pair(&emitter, "n_repeats", number));
            EMIT(emit_scalar(&emitter, "tracks", YAML_PLAIN_SCALAR_STYLE));
            EMIT(emit_mapping(&emitter, true));
            for (j = 0; j < sequence->num_tracks; j++) {
                const MM_File_Sequence_Track *track = &sequence->tracks[j];
                EMIT(emit_scalar(&emitter, track->track_name, YAML_PLAIN_SCALAR_STYLE));
                EMIT(emit_sequence(&emitter, true));
                for (k = 0; k < track->num_assignments; k++) {
                    const MM_File_Sequence_Track_Midi_Assignment *assignment = &track->assignments[k];
                    EMIT(emit_mapping(&emitter, true));
                    EMIT(emit_pair(&emitter, "midi", assignment->midi_path));
                    EMIT(emit_pair(&emitter, "start", assignment->start));
                    EMIT(emit_pair(&emitter, "loop", assignment->loop ? "true" : "false"));
                    if (assignment->has_length) EMIT(emit_pair(&emitter, "length", assignment->length));
                    EMIT(emit_mapping(&emitter, false));
                }
                EMIT(emit_sequence(&emitter, false));
            }
            EMIT(emit_mapping(&emitter, false));
            EMIT(emit_mapping(&emitter, false));
        }
        EMIT(emit_sequence(&emitter, false));
        EMIT(emit_mapping(&emitter, false));
    }
    EMIT(emit_mapping(&emitter, false));
    EMIT(emit_mapping(&emitter, false));
    EMIT(yaml_document_end_event_initialize(&event, 1) && yaml_emitter_emit(&emitter, &event));
    EMIT(yaml_stream_end_event_initialize(&event) && yaml_emitter_emit(&emitter, &event));
#undef EMIT
    yaml_emitter_delete(&emitter);
    if (fclose(stream) != 0) ok = 0;
    if (!ok) return fail(filepath, "failed to write YAML project");
    return 0;
}
