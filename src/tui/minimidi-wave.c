#include "minimidi-wave.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static MM_WaveExpr *clone(const MM_WaveExpr *source)
{
    MM_WaveExpr *node = calloc(1, sizeof(*node));
    if (!node) return NULL;
    *node = *source;
    node->children = NULL;
    node->child_names = NULL;
    node->n_children = 0;
    if (source->n_children) {
        node->children = calloc(source->n_children, sizeof(*node->children));
        node->child_names = calloc(source->n_children, sizeof(*node->child_names));
        if (!node->children || !node->child_names) goto fail;
        for (size_t i = 0; i < source->n_children; i++) {
            node->n_children++;
            node->children[i] = clone(source->children[i]);
            node->child_names[i] = strdup(source->child_names[i]);
            if (!node->children[i] || !node->child_names[i]) goto fail;
        }
    }
    return node;
fail:
    MM_WaveExpr_free(node);
    return NULL;
}

static bool preset(MM_WaveEditor *e, const MM_Project *p, size_t which)
{
    MM_WaveExpr primitive = {.primitive = (MM_WaveType)which, .amplitude = 1,
                             .frequency_multiplier = 1, .split = 0.5};
    MM_WaveExpr *root = clone(which < 3 ? &primitive : p->file->wave_shapes[which-3].expression);
    if (!root) return false;
    MM_WaveExpr_free(e->root);
    e->root = root;
    e->preset = which;
    e->node = 0;
    e->field = 0;
    return true;
}

static bool expressions_equal(const MM_WaveExpr *a, const MM_WaveExpr *b)
{
    if (a->kind != b->kind || a->n_children != b->n_children) return false;
    if (a->kind == MM_WAVE_EXPR_PRIMITIVE) {
        if (a->primitive != b->primitive || a->amplitude != b->amplitude
            || a->frequency_multiplier != b->frequency_multiplier || a->phase != b->phase)
            return false;
        if (a->primitive == MM_WAVE_TRIANGLE && a->tilt != b->tilt) return false;
        if (a->primitive == MM_WAVE_SQUARE && (a->split != b->split || a->lean != b->lean))
            return false;
    }
    for (size_t i = 0; i < a->n_children; i++) {
        if (strcmp(a->child_names[i], b->child_names[i])
            || !expressions_equal(a->children[i], b->children[i])) return false;
    }
    return true;
}

bool MM_WaveEditor_equal(const MM_WaveEditor *left, const MM_WaveEditor *right)
{
    return left->preset == right->preset && expressions_equal(left->root, right->root);
}

bool MM_WaveEditor_copy(MM_WaveEditor *editor, const MM_WaveEditor *source)
{
    MM_WaveExpr *root = clone(source->root);
    if (!root) return false;
    *editor = *source;
    editor->root = root;
    editor->input[0] = 0;
    return true;
}

bool MM_WaveEditor_open(MM_WaveEditor *e, const MM_Project *p, size_t track)
{
    if (e->root) return true;
    const MM_Track *t = &p->tracks_arr[track];
    if (t->n_pads) return false;
    size_t which = t->wavetable ? 3 + (size_t)(t->wavetable - p->wave_tables) : (size_t)t->wave;
    return preset(e, p, which);
}

/* Index the tree in display order, retaining the YAML component labels. */
static MM_WaveExpr *visit(MM_WaveExpr *n, size_t *index, const char **label)
{
    if (*index == 0) return n;
    --*index;
    for (size_t i = 0; i < n->n_children; i++) {
        *label = n->child_names[i];
        MM_WaveExpr *found = visit(n->children[i], index, label);
        if (found) return found;
    }
    return NULL;
}

/* A primitive becomes the first child of a sum when adding a harmonic.
   Existing operation nodes retain their operation and child labels. */
static bool add_component(MM_WaveExpr *node)
{
    size_t old = node->n_children;
    size_t count = old ? old + 1 : 2;
    MM_WaveExpr **children = calloc(count, sizeof(*children));
    char **names = calloc(count, sizeof(*names));
    MM_WaveExpr extra = {.primitive = MM_WAVE_SIN, .amplitude = 0.1,
                         .frequency_multiplier = 2, .split = 0.5};
    if (!children || !names) goto fail;
    if (old) {
        memcpy(children, node->children, old * sizeof(*children));
        memcpy(names, node->child_names, old * sizeof(*names));
    } else {
        children[0] = clone(node);
        names[0] = strdup("fundamental");
        if (!children[0] || !names[0]) goto fail;
    }
    char label[40];
    snprintf(label, sizeof(label), "component_%zu", count);
    children[count-1] = clone(&extra);
    names[count-1] = strdup(label);
    if (!children[count-1] || !names[count-1]) goto fail;
    free(node->children);
    free(node->child_names);
    node->children = children;
    node->child_names = names;
    node->n_children = count;
    if (!old) node->kind = MM_WAVE_EXPR_SUM;
    return true;
fail:
    for (size_t i = old; i < count; i++) {
        if (children) MM_WaveExpr_free(children[i]);
        if (names) free(names[i]);
    }
    free(children);
    free(names);
    return false;
}

static int last_field(const MM_WaveExpr *n)
{
    if (n->kind != MM_WAVE_EXPR_PRIMITIVE) return 2;
    return n->primitive == MM_WAVE_SQUARE ? 7 : n->primitive == MM_WAVE_TRIANGLE ? 6 : 5;
}

static double *parameter(MM_WaveExpr *n, int field)
{
    switch (field) {
        case 3: return &n->amplitude;
        case 4: return &n->frequency_multiplier;
        case 5: return &n->phase;
        case 6: return n->primitive == MM_WAVE_TRIANGLE ? &n->tilt : &n->split;
        default: return &n->lean;
    }
}

void MM_WaveEditor_key(MM_WaveEditor *e, const MM_Project *p, int key)
{
    size_t index = e->node;
    const char *label = "root";
    MM_WaveExpr *n = visit(e->root, &index, &label);
    if (key == 'a') {
        if (!add_component(n)) beep();
        e->field = 1;
        return;
    }
    if (key == 'd' && n->n_children) {
        size_t last = --n->n_children;
        MM_WaveExpr_free(n->children[last]);
        free(n->child_names[last]);
        if (!last) {
            free(n->children);
            free(n->child_names);
            *n = (MM_WaveExpr){.primitive = MM_WAVE_SQUARE, .amplitude = 1,
                               .frequency_multiplier = 1, .split = 0.5};
        }
        e->field = 1;
        return;
    }
    if (key == KEY_UP || key == KEY_DOWN) {
        int count = last_field(n) + 1;
        e->field = (e->field + count + (key == KEY_DOWN ? 1 : -1)) % count;
        e->input[0] = 0;
        return;
    }
    int d = key == KEY_RIGHT ? 1 : key == KEY_LEFT ? -1 : 0;
    if (d && e->field == 0) {
        size_t count = 3 + p->n_wave_tables;
        if (!preset(e, p, (e->preset + (d > 0 ? 1 : count-1)) % count)) beep();
    } else if (d && e->field == 1) {
        index = d > 0 ? e->node+1 : e->node ? e->node-1 : 0;
        size_t target = index;
        if (visit(e->root, &index, &label)) e->node = target;
    } else if (d && e->field == 2) {
        if (n->n_children) n->kind = n->kind == MM_WAVE_EXPR_SUM ? MM_WAVE_EXPR_MULTIPLY : MM_WAVE_EXPR_SUM;
        else n->primitive = (n->primitive + 3 + d) % 3;
    } else if (e->field >= 3) {
        double *v = parameter(n, e->field);
        size_t len = strlen(e->input);
        if (key == KEY_BACKSPACE || key == 127 || key == '\b') {
            if (len) e->input[len-1] = 0;
            return;
        }
        if (key > 0 && key < 128 && strchr("0123456789.-+eE", key)) {
            if (len+1 < sizeof(e->input)) {
                e->input[len] = (char)key;
                e->input[len+1] = 0;
            }
            return;
        }
        if (!d && key != '\n' && key != KEY_ENTER) return;
        char *end;
        double value = d ? *v + d * (e->field == 4 || e->field == 5 ? 1 : 0.05)
                         : strtod(e->input, &end);
        if ((!d && (!len || *end)) || !isfinite(value) ||
            (e->field == 4 && (value < 1 || value > 64 || floor(value) != value)) ||
            (v == &n->tilt && fabs(value) > 1) ||
            (v == &n->split && (value < n->lean || value > 1)) ||
            (v == &n->lean && (value < 0 || value > n->split))) {
            beep();
            return;
        }
        *v = value;
        e->input[0] = 0;
    }
}

void MM_WaveEditor_draw(MM_WaveEditor *e, const MM_Project *p, WINDOW *w)
{
    size_t index = e->node;
    const char *label = "root";
    MM_WaveExpr *n = visit(e->root, &index, &label);
    const char *names[] = {"Preset", "Component", "Type", "Amplitude", "Multiplier",
                           "Phase", n->primitive == MM_WAVE_TRIANGLE ? "Tilt" : "Split", "Lean"};
    const char *values[] = {e->preset < 3 ? mm_wave_to_str(e->preset) :
        p->file->wave_shapes[e->preset-3].name, label,
        n->n_children ? (n->kind == MM_WAVE_EXPR_SUM ? "sum" : "multiply") : mm_wave_to_str(n->primitive)};
    mvwaddstr(w, 0, 2, " Wave configuration ");
    int rows = getmaxy(w)-5;
    int first = e->field >= rows ? e->field - rows + 1 : 0;
    for (int i = first; i <= last_field(n) && i-first < rows; i++) {
        char number[50];
        if (i >= 3) snprintf(number, sizeof(number), "%.8g", *parameter(n,i));
        mvwprintw(w, 1+i-first, 2, "%c %-10s %.20s", i == e->field ? '>' : ' ', names[i],
                  i < 3 ? values[i] : e->field == i && e->input[0] ? e->input : number);
    }
    mvwaddnstr(w,getmaxy(w)-4,2,"a: add child   d: drop last child",getmaxx(w)-4);
    mvwaddnstr(w,getmaxy(w)-3,2,"Up/down: field   Left/right: change",getmaxx(w)-4);
    mvwaddnstr(w,getmaxy(w)-2,2,"Enter: value/apply   Esc: cancel",getmaxx(w)-4);
}
