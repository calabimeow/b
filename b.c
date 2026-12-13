#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <ctype.h>
#include <string.h>
#include <stdarg.h>

#ifdef _WIN32
    #define WIN32_LEAN_AND_MEAN
    #include <windows.h>
#endif

typedef int32_t word;

typedef enum
{
    TIDENT,
    TNUM,
    TPUNCT,
    TSTR,
    TEOF
}tkind;

typedef struct
{
    tkind kind;
    word val;
    char *loc;
    char len;
    char str[64];
}token;

typedef enum
{
    NNUM,
    NSTR,
    NRETURN,
    NIF,
    NFOR,
    NDO,
    NBREAK,
    NNEXT,
    NGOTO,
    NSWITCH,
    NCASE,
    NDEFAULT,
    NVAR,
    NFUNC,
    NFUNCALL,
    NBLOCK,
    NLABEL,
    NASSIGN,
    NADD,
    NSUB,
    NMUL,
    NDIV,
    NMOD,
    NSHL,
    NSHR,
    NEQ,
    NNE,
    NLE,
    NLT,
    NAND,
    NOR,
    NNOT,
    NBAND,
    NBOR,
    NBXOR,
    NBNOT,
    NCOND,
    NNEG,
    NDEREF,
    NADDR,
    NPSDEC,
    NPSINC,
    NPRDEC,
    NPRINC
}nkind;

typedef struct sym sym;
struct sym
{
    int local;
    int param;
    int extrn;
    int offset;
    int arr;
    int arrsize;
    char name[8];
};

typedef struct node node;
struct node
{
    nkind kind;
    node *lhs;
    node *rhs;
    node *cond;
    node *then;
    node *els;
    node *init;
    node *inc;
    node *args[8];
    node *body[64];
    node *cases[32];
    node *dflt;

    sym *s;

    word val;
    int argc;
    int frame;
    int strid;
    int casesc;

    char name[8];
    char namelen;
    char str[64];
};

typedef struct
{
    sym *syms[256];
    int symsc;
}scope;

size_t pos;

int tokensc;
int nodesc;
int symsc;
int strc;
int depth;
int curoff;
int srcsize;
int foutbin;
int foutasm;
int fnostd;

token tokens[2048];
node nodes[1024];
sym syms[256];
scope scopes[32];
char src[65536];
char selfdir[256];
char incdirs[32][256];
char incfiles[64][256];
int incdirsc;

FILE *infile;
FILE *outasm;

void println(char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vfprintf(outasm, fmt, ap);
    va_end(ap);
    fprintf(outasm, "\n");
}

void errorat(token t, char *fmt, ...)
{
    char *start = t.loc;
    char *end = t.loc;

    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);

    while (start > src && start[-1] != '\n')
        start--;

    while (*end && *end != '\n')
        end++;

    fprintf(stderr, "%.*s\n", (int)(end - start), start);
    fprintf(stderr, "%*s^\n", (int)(t.loc - start + 1), "");
    exit(1);
}

void tadd(tkind kind, char *start, char *end, word val)
{
    token t;
    t.kind = kind;
    t.loc = start;
    t.len = end - start;
    t.val = val;
    tokens[tokensc++] = t;
}

node *nadd(nkind kind, node *lhs, node *rhs, word val)
{
    node *n = &nodes[nodesc++];
    n->kind = kind;
    n->lhs = lhs;
    n->rhs = rhs;
    n->val = val;
    return n;
}

int equal(token t, char *c)
{
    return memcmp(t.loc, c, t.len) == 0 && c[(int)t.len] == '\0';
}

void skip(char *c)
{
    if (!equal(tokens[pos], c))
        errorat(tokens[--pos], "expected '%s'\n", c);
    pos++;
}

char escchar(char c)
{
    switch (c)
    {
        case '0':
            return '\0';
        case 'e':
            return '\4';
        case 't':
            return '\t';
        case 'n':
            return '\n';
        case '*':
            return '*';
        case '\'':
            return '\'';
        case '"':
            return '"';
        default:
            return c;
    }
}

void tknz()
{
    char *ops[] =
    {
        "==", "!=", "<=", ">=", "=+", "=-", "=*", "=/", "=%",
        "=<<", "=>>", "&&", "||", "++", "--", "+", "-", "*", "/", "%",
        "=", "<<", ">>", "!", "?", ">", "<", "(", ")", "[", "]",
        "{", "}", ";", ",", ":",
        "&", "|", "^", "~"
    };
    char *p = src;

    while (*p)
    {
        if (isspace(*p))
        {
            p++;
            continue;
        }

        if (strncmp(p, "/*", 2) == 0)
        {
            char *q = strstr(p + 2, "*/");
            if (!q)
            {
                fprintf(stderr, "unclosed block comment\n");
                exit(1);
            }
            p = q + 2;
            continue;
        }

        if (strncmp(p, "//", 2) == 0)
        {
            while (*p != '\n')
                p++;
            continue;
        }

        if (isdigit(*p))
        {
            word val;
            char *start = p;

            if (*p == '0' && *(p + 1) == 'x')
            {
                p += 2;
                while (isxdigit(*p))
                    p++;
                val = (int)strtol(start + 2, NULL, 16);
            }
            else
            {
                while (isdigit(*p))
                    p++;
                val = (int)strtol(start, NULL, 10);
            }

            tadd(TNUM, start, p, val);
            continue;
        }

        if (isalpha(*p) || *p == '_')
        {
            char *start = p;
            while (isalnum(*p) || *p == '_')
                p++;
            tadd(TIDENT, start, p, 0);
            continue;
        }

        if (*p == '\'')
        {
            word val = 0;
            int i = 0;
            p++;

            while (*p && *p != '\'' && i < 4)
            {
                char c = *p;
                if (c == '*')
                {
                    p++;
                    if (*p)
                        c = escchar(*p);
                }
                val |= c << 8 * i;
                i++;
                p++;
            }

            tadd(TNUM, p - 1, p, val);
            if (*p == '\'')
                p++;
            continue;
        }

        if (*p == '"')
        {
            char buf[64];
            int i = 0;
            char *start = p;
            p++;
            while (*p && *p != '"')
            {
                char c = *p;
                if (c == '*')
                {
                    p++;
                    if (*p)
                        c = escchar(*p);
                }
                buf[i++] = c;
                p++;
            }
            buf[i] = '\0';
            if (*p == '"')
                p++;
            tadd(TSTR, start, p, 0);
            memcpy(tokens[tokensc - 1].str, buf, i + 1);
            continue;
        }

        if (ispunct(*p))
        {
            char *op = NULL;
            int i = 0;

            for (i = 0; ops[i]; i++)
            {
                size_t l = strlen(ops[i]);
                if (strncmp(p, ops[i], l) == 0)
                {
                    op = ops[i];
                    break;
                }
            }

            tadd(TPUNCT, p, p + strlen(op), 0);
            p += strlen(op);
            continue;
        }

        p++;
    }

    tadd(TEOF, p, p, 0);
}

sym *findsym(char *name)
{
    int d, i;
    for (d = depth; d >= 0; d--)
    {
        int gscope = (d == 0);
        for (i = 0; i < scopes[d].symsc; i++)
        {
            sym *s = scopes[d].syms[i];
            if (strcmp(s->name, name) != 0)
                continue;
            if (depth > 0 && gscope && !s->extrn)
                continue;
            return s;
        }
    }
    return NULL;
}

sym *sadd(char *name, int local)
{
    sym *s = &syms[symsc++];
    strncpy(s->name, name, 7);
    s->name[7] = '\0';
    s->local = local;
    s->param = 0;
    s->offset = 0;
    s->extrn = 0;
    scopes[depth].syms[scopes[depth].symsc++] = s;
    return s;
}

int count()
{
    static int c = 0;
    return c++;
}

node *stmt();
node *assign();
node *or();
node *and();
node *band();
node *bxor();
node *bor();
node *equality();
node *cond();
node *relat();
node *bshift();
node *add();
node *mul();
node *postfix();
node *unary();
node *primary();

node *stmt()
{
    token t = tokens[pos];
    node *n;

    if (equal(t, ";"))
    {
        pos++;
        return stmt();
    }

    if (equal(t, "{"))
    {
        int i = 0;
        int savesc = scopes[depth + 1].symsc;
        pos++;
        depth++;
        n = nadd(NBLOCK, NULL, NULL, 0);
        while (!equal(tokens[pos], "}"))
            n->body[i++] = stmt();
        skip("}");
        depth--;
        scopes[depth + 1].symsc = savesc;
        return n;
    }

    if (equal(t, "return"))
    {
        pos++;
        n = nadd(NRETURN, NULL, NULL, 0);
        if (equal(tokens[pos], ";"))
        {
            pos++;
            return n;
        }
        n->lhs = assign();
        skip(";");
        return n;
    }

    if (equal(t, "if"))
    {
        n = nadd(NIF, NULL, NULL, 0);
        pos++;
        skip("(");
        n->cond = assign();
        skip(")");
        n->then = stmt();
        if (equal(tokens[pos], "else"))
        {
            pos++;
            n->els = stmt();
        }
        return n;
    }

    if (equal(t, "for"))
    {
        n = nadd(NFOR, NULL, NULL, 0);
        pos++;
        skip("(");
        n->init = assign();
        skip(";");
        n->cond = relat();
        skip(";");
        n->inc = assign();
        skip(")");
        n->then = stmt();
        return n;
    }

    if (equal(t, "do"))
    {
        n = nadd(NDO, NULL, NULL, 0);
        pos++;
        n->then = stmt();
        skip("while");
        skip("(");
        n->cond = assign();
        skip(")");
        skip(";");
        return n;
    }

    if (equal(t, "while"))
    {
        n = nadd(NFOR, NULL, NULL, 0);
        pos++;
        skip("(");
        n->cond = assign();
        skip(")");
        n->then = stmt();
        return n;
    }

    if (equal(t, "repeat"))
    {
        n = nadd(NFOR, NULL, NULL, 0);
        pos++;
        n->cond = nadd(NNUM, NULL, NULL, 1);
        n->then = stmt();
        return n;
    }

    if (equal(t, "break"))
    {
        n = nadd(NBREAK, NULL, NULL, 0);
        pos++;
        skip(";");
        return n;
    }

    if (equal(t, "next"))
    {
        n = nadd(NNEXT, NULL, NULL, 0);
        pos++;
        skip(";");
        return n;
    }

    if (equal(t, "goto"))
    {
        pos++;
        n = nadd(NGOTO, NULL, NULL, 0);
        t = tokens[pos];
        memcpy(n->name, t.loc, t.len);
        n->name[(int)t.len] = '\0';
        pos++;
        skip(";");
        return n;
    }

    if (equal(t, "switch"))
    {
        n = nadd(NSWITCH, NULL, NULL, 0);
        pos++;
        skip("(");
        n->cond = assign();
        skip(")");
        skip("{");

        while (!equal(tokens[pos], "}"))
        {
            if (equal(tokens[pos], "case"))
            {
                node *c, *b;
                int j = 0;
                pos++;

                c = nadd(NCASE, NULL, NULL, tokens[pos].val);
                pos++;
                skip(":");
                b = nadd(NBLOCK, NULL, NULL, 0);

                while (!equal(tokens[pos], "case") &&
                        !equal(tokens[pos], "default") &&
                        !equal(tokens[pos], "}"))
                    b->body[j++] = stmt();
                c->then = b;
                n->cases[n->casesc++] = c;
            }
            else if (equal(tokens[pos], "default"))
            {
                pos++;
                skip(":");
                n->dflt = stmt();
            }
            else
                stmt();
        }
        skip("}");
        return n;
    }

    if (equal(t, "case"))
    {
        fprintf(stderr, "case without switch\n");
        exit(1);
    }

    if (equal(t, "default"))
    {
        fprintf(stderr, "default without switch\n");
        exit(1);
    }

    if (equal(t, "auto"))
    {
        node *b = nadd(NBLOCK, NULL, NULL, 0);
        int i = 0;
        pos++;

        for (;;)
        {
            token t = tokens[pos];
            sym *s;
            char name[8];
            pos++;

            memcpy(name, t.loc, t.len);
            name[(int)t.len] = '\0';
            s = sadd(name, 1);
            s->local = 1;

            if (equal(tokens[pos], "["))
            {
                int size;
                pos++;
                size = tokens[pos].val;
                pos++;
                s->arr = 1;
                s->arrsize = size + 1;
                curoff += 4 * s->arrsize;
                s->offset = curoff;

                n = nadd(NVAR, NULL, NULL, 0);
                n->s = s;
                b->body[i++] = n;
                skip("]");
            }
            else
            {
                s->arr = 0;
                curoff += 4;
                s->offset = curoff;

                n = nadd(NVAR, NULL, NULL, 0);

                if (tokens[pos].kind == TNUM)
                {
                    n->val = tokens[pos].val;
                    pos++;
                }

                n->s = s;
                b->body[i++] = n;
            }

            if (equal(tokens[pos], ","))
            {
                pos++;
                continue;
            }
            break;
        }

        skip(";");
        return b;
    }

    if (equal(t, "extrn"))
    {
        pos++;
        for (;;)
        {
            char name[8];
            token t = tokens[pos];
            pos++;

            memcpy(name, t.loc, t.len);
            name[(int)t.len] = '\0';

            if (!findsym(name))
                sadd(name, 0)->extrn = 1;

            if (equal(tokens[pos], ","))
            {
                pos++;
                continue;
            }
            break;
        }
        skip(";");
        return nadd(NBLOCK, NULL, NULL, 0);
    }

    if (depth == 0 && t.kind == TIDENT)
    {
        token next = tokens[pos + 1];

        if (equal(next, "["))
        {
            int size;
            sym *s;
            char name[8];

            pos += 2;
            size = tokens[pos].val;
            pos++;
            skip("]");

            memcpy(name, t.loc, t.len);
            name[(int)t.len] = '\0';

            s = sadd(name, 0);
            s->arr = 1;
            s->arrsize = size + 1;

            n = nadd(NVAR, NULL, NULL, 0);
            n->s = s;

            if (equal(tokens[pos], ";"))
            {
                skip(";");
                return n;
            }

            for (;;)
            {
                n->args[n->argc++] = assign();
                if (equal(tokens[pos], ","))
                {
                    pos++;
                    continue;
                }
                break;
            }

            skip(";");
            return n;
        }

        if (equal(next, ";"))
        {
            char name[8];
            sym *s;
            pos++;
            pos++;
            memcpy(name, t.loc, t.len);
            name[(int)t.len] = '\0';

            s = sadd(name, 0);
            n = nadd(NVAR, NULL, NULL, 0);
            n->s = s;
            return n;
        }

        if (next.kind == TNUM && equal(tokens[pos + 2], ";"))
        {
            char name[8];
            word init = next.val;
            sym *s;
            pos += 3;
            memcpy(name, t.loc, t.len);
            name[(int)t.len] = '\0';

            s = sadd(name, 0);
            n = nadd(NVAR, NULL, NULL, init);
            n->s = s;
            return n;
        }
    }

    n = assign();
    if (n && n->kind != NFUNC && n->kind != NLABEL)
        skip(";");
    return n;
}

node *assign()
{
    node *n = or();
    nkind op = 0;
    node *a;

    if (equal(tokens[pos], "="))
    {
        node *a;
        pos++;
        a = nadd(NASSIGN, n, assign(), 0);
        if (n->kind == NVAR)
            a->s = n->s;
        return a;
    }

    if (equal(tokens[pos], "=+"))
        op = NADD;
    else if (equal(tokens[pos], "=-"))
        op = NSUB;
    else if (equal(tokens[pos], "=*"))
        op = NMUL;
    else if (equal(tokens[pos], "=/"))
        op = NDIV;
    else if (equal(tokens[pos], "=%"))
        op = NMOD;
    else if (equal(tokens[pos], "=<<"))
        op = NSHL;
    else if (equal(tokens[pos], "=>>"))
        op = NSHR;
    else
        return n;

    pos++;

    a = nadd(NASSIGN, n, nadd(op, n, assign(), 0), 0);
    if (n->kind == NVAR)
        a->s = n->s;
    return a;
}

node *or()
{
    node *n = and();
    while (equal(tokens[pos], "||"))
    {
        pos++;
        n = nadd(NOR, n, and(), 0);
    }
    return n;
}

node *and()
{
    node *n = bor();
    while (equal(tokens[pos], "&&"))
    {
        pos++;
        n = nadd(NAND, n, bor(), 0);
    }
    return n;
}

node *bor()
{
    node *n = bxor();
    while (equal(tokens[pos], "|"))
    {
        pos++;
        n = nadd(NBOR, n, bxor(), 0);
    }
    return n;
}

node *bxor()
{
    node *n = band();
    while (equal(tokens[pos], "^"))
    {
        pos++;
        n = nadd(NBXOR, n, band(), 0);
    }
    return n;
}

node *band()
{
    node *n = equality();
    while (equal(tokens[pos], "&"))
    {
        pos++;
        n = nadd(NBAND, n, cond(), 0);
    }
    return n;
}

node *equality()
{
    node *n = cond();
    for (;;)
    {
        if (equal(tokens[pos], "=="))
        {
            pos++;
            n = nadd(NEQ, n, cond(), 0);
            continue;
        }
        if (equal(tokens[pos], "!="))
        {
            pos++;
            n = nadd(NNE, n, cond(), 0);
            continue;
        }
        return n;
    }
}

node *cond()
{
    node *c = relat();
    node *n;

    if (!equal(tokens[pos], "?"))
        return c;

    pos++;
    n = nadd(NCOND, NULL, NULL, 0);
    n->cond = c;
    n->then = assign();
    skip(":");
    n->els = cond();
    return n;
}

node *relat()
{
    node *n = bshift();
    for (;;)
    {
        if (equal(tokens[pos], "<"))
        {
            pos++;
            n = nadd(NLT, n, bshift(), 0);
            continue;
        }
        if (equal(tokens[pos], "<="))
        {
            pos++;
            n = nadd(NLE, n, bshift(), 0);
            continue;
        }
        if (equal(tokens[pos], ">"))
        {
            pos++;
            n = nadd(NLT, bshift(), n, 0);
            continue;
        }
        if (equal(tokens[pos], ">="))
        {
            pos++;
            n = nadd(NLE, bshift(), n, 0);
            continue;
        }
        return n;
    }
}

node *bshift()
{
    node *n = add();
    for (;;)
    {
        if (equal(tokens[pos], "<<"))
        {
            pos++;
            n = nadd(NSHL, n, add(), 0);
            continue;
        }
        if (equal(tokens[pos], ">>"))
        {
            pos++;
            n = nadd(NSHR, n, add(), 0);
            continue;
        }
        return n;
    }
}

node *add()
{
    node *n = mul();
    for (;;)
    {
        if (equal(tokens[pos], "+"))
        {
            pos++;
            n = nadd(NADD, n, mul(), 0);
            continue;
        }
        if (equal(tokens[pos], "-"))
        {
            pos++;
            n = nadd(NSUB, n, mul(), 0);
            continue;
        }
        return n;
    }
}

node *mul()
{
    node *n = postfix();
    for (;;)
    {
        if (equal(tokens[pos], "*"))
        {
            pos++;
            n = nadd(NMUL, n, postfix(), 0);
            continue;
        }
        if (equal(tokens[pos], "/"))
        {
            pos++;
            n = nadd(NDIV, n, postfix(), 0);
            continue;
        }
        if (equal(tokens[pos], "%"))
        {
            pos++;
            n = nadd(NMOD, n, postfix(), 0);
            continue;
        }
        return n;
    }
}

node *postfix()
{
    node *n = unary();
    for (;;)
    {
        if (equal(tokens[pos], "++"))
        {
            pos++;
            n = nadd(NPSINC, n, NULL, 0);
            continue;
        }
        if (equal(tokens[pos], "--"))
        {
            pos++;
            n = nadd(NPSDEC, n, NULL, 0);
            continue;
        }
        return n;
    }
}

node *unary()
{
    if (equal(tokens[pos], "-"))
    {
        pos++;
        return nadd(NNEG, unary(), NULL, 0);
    }
    if (equal(tokens[pos], "!"))
    {
        pos++;
        return nadd(NNOT, unary(), NULL, 0);
    }
    if (equal(tokens[pos], "*"))
    {
        pos++;
        return nadd(NDEREF, unary(), NULL, 0);
    }
    if (equal(tokens[pos], "&"))
    {
        pos++;
        return nadd(NADDR, unary(), NULL, 0);
    }
    if (equal(tokens[pos], "++"))
    {
        pos++;
        return nadd(NPRINC, unary(), NULL, 0);
    }
    if (equal(tokens[pos], "--"))
    {
        pos++;
        return nadd(NPRDEC, unary(), NULL, 0);
    }
    return primary();
}

node *primary()
{
    node *n;
    sym *s;
    char name[8];
    token namet;
    token t = tokens[pos];

    if (equal(t, "("))
    {
        node *n;
        pos++;
        n = assign();
        skip(")");
        return n;
    }

    if (t.kind == TSTR)
    {
        pos++;
        n = nadd(NSTR, NULL, NULL, 0);
        n->strid = strc++;
        memcpy(n->str, t.str, strlen(t.str) + 1);
        return n;
    }

    if (t.kind == TNUM)
    {
        pos++;
        return nadd(NNUM, NULL, NULL, t.val);
    }

    if (t.kind != TIDENT)
        return NULL;

    namet = tokens[pos];
    pos++;

    if (equal(tokens[pos], ":"))
    {
        pos++;
        n = nadd(NLABEL, NULL, NULL, 0);
        memcpy(n->name, namet.loc, namet.len);
        n->name[(int)namet.len] = '\0';
        return n;
    }

    if (equal(tokens[pos], "["))
    {
        node *idx, *base, *scaled, *sum;
        sym *s;
        pos++;
        idx = assign();
        skip("]");

        memcpy(name, namet.loc, namet.len);
        name[(int)namet.len] = '\0';
        s = findsym(name);
        if (!s)
        {
            fprintf(stderr, "undefined symbol '%s'\n", name);
            exit(1);
        }

        base = nadd(NVAR, NULL, NULL, 0);
        base->s = s;

        scaled = nadd(NMUL, idx, nadd(NNUM, NULL, NULL, 4), 0);
        sum = nadd(NADD, base, scaled, 0);
        return nadd(NDEREF, sum, NULL, 0);
    }

    if (equal(tokens[pos], "("))
    {
        size_t save = pos;
        int pdepth = 1;
        int def;
        sym *fs;
        node *n;
        pos++;

        while (pdepth)
        {
            if (equal(tokens[pos], "("))
                pdepth++;
            else if (equal(tokens[pos], ")"))
                pdepth--;
            pos++;
        }

        def = equal(tokens[pos], "{");
        pos = save;

        if (def)
        {
            node *n;
            int pcount = 0;
            int i, saveoff;
            int savesc = scopes[depth + 1].symsc;
            pos++;
            depth++;

            n = nadd(NFUNC, NULL, NULL, 0);
            memcpy(n->name, namet.loc, namet.len);
            n->name[(int)namet.len] = '\0';

            while (!equal(tokens[pos], ")"))
            {
                sym *s;
                token pt = tokens[pos];
                char pname[8];
                memcpy(pname, pt.loc, pt.len);
                pname[(int)pt.len] = '\0';
                pos++;

                s = sadd(pname, 1);
                s->param = 1;
                s->offset = -(8 + 4 * pcount);
                pcount++;

                if (equal(tokens[pos], ","))
                    pos++;
            }
            skip(")");

            saveoff = curoff;
            curoff = 0;

            skip("{");
            i = 0;
            while (!equal(tokens[pos], "}"))
                n->body[i++] = stmt();
            skip("}");

            n->frame = curoff;
            curoff = saveoff;

            depth--;
            scopes[depth + 1].symsc = savesc;
            return n;
        }

        pos++;
        n = nadd(NFUNCALL, NULL, NULL, 0);
        memcpy(n->name, namet.loc, namet.len);
        n->name[(int)namet.len] = '\0';

        memcpy(name, namet.loc, namet.len);
        name[(int)namet.len] = '\0';

        fs = findsym(name);
        if (!fs || !fs->extrn)
        {
            fprintf(stderr, "undefined symbol '%s'\n", name);
            exit(1);
        }

        if (equal(tokens[pos], ")"))
        {
            skip(")");
            return n;
        }

        for (;;)
        {
            n->args[n->argc++] = assign();
            if (equal(tokens[pos], ","))
            {
                pos++;
                continue;
            }
            break;
        }

        skip(")");
        return n;
    }

    memcpy(name, namet.loc, namet.len);
    name[(int)namet.len] = '\0';
    s = findsym(name);
    if (!s)
    {
        fprintf(stderr, "undefined symbol '%s'\n", name);
        exit(1);
    }
    n = nadd(NVAR, NULL, NULL, 0);
    n->s = s;
    return n;
}

void genexpr(node n);

void genaddr(node n)
{
    if (n.kind == NDEREF)
    {
        genexpr(*n.lhs);
        return;
    }

    if (n.s->local)
    {
        if (n.s->param)
            println("\tlea eax, [ebp+%d]", -n.s->offset);
        else
            println("\tlea eax, [ebp-%d]", n.s->offset);
    }
    else
        println("\tmov eax, %s", n.s->name);
}

void genexpr(node n)
{
    int v = 1;
    switch (n.kind)
    {
        case NNUM:
            println("\tmov eax, %d", n.val);
            return;
        case NVAR:
            genaddr(n);
            if (!n.s->arr)
                println("\tmov eax, [eax]");
            return;
        case NSTR:
            println("\tmov eax, S.%d", n.strid);
            return;
        case NFUNCALL:
        {
            int i;
            for (i = n.argc - 1; i >= 0; i--)
            {
                genexpr(*n.args[i]);
                println("\tpush eax");
            }
            println("\tcall F.%s", n.name);
            if (n.argc)
                println("\tadd esp, %d", n.argc * 4);
            return;
        }
        case NASSIGN:
            genaddr(*n.lhs);
            println("\tpush eax");
            genexpr(*n.rhs);
            println("\tpop ecx");
            println("\tmov [ecx], eax");
            return;
        case NAND:
        {
            int c = count();
            genexpr(*n.lhs);
            println("\tcmp eax, 0");
            println("\tje L.false.%d", c);
            genexpr(*n.rhs);
            println("\tcmp eax, 0");
            println("\tje L.false.%d", c);
            println("\tmov eax, 1");
            println("\tjmp L.end.%d", c);
            println("L.false.%d:", c);
            println("\txor eax, eax");
            println("L.end.%d:", c);
            return;
        }
        case NOR:
        {
            int c = count();
            genexpr(*n.lhs);
            println("\tcmp eax, 0");
            println("\tjne L.true.%d", c);
            genexpr(*n.rhs);
            println("\tcmp eax, 0");
            println("\tjne L.true.%d", c);
            println("\txor eax, eax");
            println("\tjmp L.end.%d", c);
            println("L.true.%d:", c);
            println("\tmov eax, 1");
            println("L.end.%d:", c);
            return;
        }
        case NBAND:
            println("\tand eax, ecx");
            return;
        case NBOR:
            println("\tor eax, ecx");
            return;
        case NBXOR:
            println("\txor eax, ecx");
            return;
        case NCOND:
        {
            int c = count();
            genexpr(*n.cond);
            println("\tcmp eax, 0");
            println("\tje L.tern.else.%d", c);
            genexpr(*n.then);
            println("\tjmp L.tern.end.%d", c);
            println("L.tern.else.%d:", c);
            genexpr(*n.els);
            println("L.tern.end.%d:", c);
            return;
        }
        case NNEG:
            genexpr(*n.lhs);
            println("\tneg eax");
            return;
        case NNOT:
            genexpr(*n.lhs);
            println("\ttest eax, eax");
            println("\tsete al");
            println("\tmovzx eax, al");
            return;
        case NDEREF:
            genexpr(*n.lhs);
            println("\tmov eax, [eax]");
            return;
        case NADDR:
            genaddr(*n.lhs);
            return;
        case NPSINC:
        case NPSDEC:
        case NPRINC:
        case NPRDEC:
            genaddr(*n.lhs);

            if (n.kind == NPSDEC || n.kind == NPRDEC)
                v = -1;
            
            if (n.kind == NPSINC || n.kind == NPSDEC)
            {
                println("\tmov ecx, [eax]");
                println("\tpush eax");
                println("\tmov eax, ecx");
                println("\tadd ecx, %d", v);
                println("\tpop edx");
                println("\tmov [edx], ecx");
            }
            else
            {
                println("\tmov ecx, [eax]");
                println("\tadd ecx, %d", v);
                println("\tmov [eax], ecx");
                println("\tmov eax, ecx");
            }
            return;
        default:
            break;
    }

    genexpr(*n.rhs);
    println("\tpush eax");
    genexpr(*n.lhs);
    println("\tpop ecx");

    switch (n.kind)
    {
        case NADD:
            println("\tadd eax, ecx");
            return;
        case NSUB:
            println("\tsub eax, ecx");
            return;
        case NMUL:
            println("\timul eax, ecx");
            return;
        case NDIV:
            println("\tcdq");
            println("\tidiv ecx");
            return;
        case NMOD:
            println("\tcdq");
            println("\tidiv ecx");
            println("\tmov eax, edx");
            return;
        case NSHL:
            println("\tshl eax, cl");
            return;
        case NSHR:
            println("\tshr eax, cl");
            return;
        case NEQ:
        case NNE:
        case NLT:
        case NLE:
            println("\tcmp eax, ecx");

            if (n.kind == NEQ)
                println("\tsete al");
            else if (n.kind == NNE)
                println("\tsetne al");
            else if (n.kind == NLT)
                println("\tsetl al");
            else if (n.kind == NLE)
                println("\tsetle al");
            println("\tmovzx eax, al");
        default:
            break;
    }
}

void genstmt(node n)
{
    static char *curfname;
    static int curloop, curbreak;
    int c = 0;
    switch (n.kind)
    {
        case NVAR:
            if (n.s->local && !n.s->arr)
            {
                genaddr(n);
                println("\tmov dword [eax], %d", n.val);
            }
            return;
        case NRETURN:
            if (n.lhs)
                genexpr(*n.lhs);
            if (curfname)
                println("\tjmp L.return.%s", curfname);
            else
                println("\tjmp L.return");
            return;
        case NASSIGN:
            genexpr(n);
            return;
        case NFUNC:
        {
            char *savefn;
            int i;
            println("F.%s:", n.name);
            println("\tpush ebp");
            println("\tmov ebp, esp");
            if (n.frame)
                println("\tsub esp, %d", n.frame);

            savefn = curfname;
            curfname = n.name;

            for (i = 0; n.body[i]; i++)
                genstmt(*n.body[i]);

            println("\txor eax, eax");
            println("L.return.%s:", n.name);
            println("\tmov esp, ebp");
            println("\tpop ebp");
            println("\tret");

            curfname = savefn;
            return;
        }
        case NFUNCALL:
            genexpr(n);
            return;
        case NIF:
        {
            c = count();
            genexpr(*n.cond);
            println("\tcmp eax, 0");
            println("\tje L.else.%d", c);
            genstmt(*n.then);
            println("\tjmp L.end.%d", c);
            println("L.else.%d:", c);
            if (n.els)
                genstmt(*n.els);
            println("L.end.%d:", c);
            return;
        }
        case NFOR:
        {
            int loop = curloop;
            int brk = curbreak;
            c = count();
            curloop = c;
            curbreak = c;
            if (n.init)
                genstmt(*n.init);
            println("L.begin.%d:", c);

            if (n.cond)
            {
                genexpr(*n.cond);
                println("\tcmp eax, 0");
                println("\tje L.end.%d", c);
            }
            genstmt(*n.then);

            if (n.inc)
                genexpr(*n.inc);

            println("\tjmp L.begin.%d", c);
            println("L.end.%d:", c);
            curloop = loop;
            curbreak = brk;
            return;
        }
        case NDO:
        {
            int loop = curloop;
            int brk = curbreak;
            c = count();
            curloop = c;
            curbreak = c;

            println("L.begin.%d:", c);
            genstmt(*n.then);
            genexpr(*n.cond);
            println("\tcmp eax, 0");
            println("\tjne L.begin.%d", c);
            println("L.end.%d:", c);

            curloop = loop;
            curbreak = brk;
            return;
        }
        case NSWITCH:
        {
            int i;
            int brk = curbreak;
            c = count();
            curbreak = c;

            genexpr(*n.cond);

            for (i = 0; i < n.casesc; i++)
            {
                println("\tcmp eax, %d", n.cases[i]->val);
                println("\tje L.case.%d.%d", c, i);
            }

            if (n.dflt)
                println("\tjmp L.default.%d", c);
            else
                println("\tjmp L.end.%d", c);

            for (i = 0; i < n.casesc; i++)
            {
                println("L.case.%d.%d:", c, i);
                genstmt(*n.cases[i]->then);
            }

            if (n.dflt)
            {
                println("L.default.%d:", c);
                genstmt(*n.dflt);
            }

            println("L.end.%d:", c);
            curbreak = brk;
            return;
        }

        case NBREAK:
            println("\tjmp L.end.%d", curbreak);
            return;
        case NNEXT:
            println("\tjmp L.begin.%d", curloop);
            return;
        case NLABEL:
            println("L.%s:", n.name);
            return;
        case NGOTO:
            println("\tjmp L.%s", n.name);
            return;
        case NPSINC:
        case NPSDEC:
        case NPRINC:
        case NPRDEC:
            genexpr(n);
            return;
        case NBLOCK:
        {
            int i;
            for (i = 0; n.body[i]; i++)
                genstmt(*n.body[i]);
            return;
        }
        default:
            break;
    }
}

int hasext(char *name, char *ext)
{
    size_t n = strlen(name);
    size_t e = strlen(ext);
    return n > e && strcmp(name + n - e, ext) == 0;
}

int getinc()
{
    int n = 0;
    int i;
    size_t len;

    #ifdef _WIN32

    WIN32_FIND_DATAA fd;
    HANDLE h;
    char path[300];
    char dir[256];

    for (i = 0; i < incdirsc; i++)
    {
        snprintf(dir, sizeof(dir), "%s", incdirs[i]);

        len = strlen(dir);
        while (dir[len - 1] == '\\' || dir[len - 1] == '/')
        {
            len--;
            dir[len] = '\0';
        }

        snprintf(path, sizeof(path), "%s\\*", dir);

        h = FindFirstFileA(path, &fd);
        if (h == INVALID_HANDLE_VALUE)
            continue;

        while (FindNextFileA(h, &fd))
        {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                continue;

            if (!hasext(fd.cFileName, ".asm") &&
                    !hasext(fd.cFileName, ".inc"))
                continue;

            snprintf(incfiles[n], 256, "%s\\%s", dir, fd.cFileName);
            n++;
        }

        FindClose(h);
    }

    #endif

    return n;
}

void parse()
{
    node *roots[256];
    int rootsc = 0;
    int i, j, data = 0;

    while (tokens[pos].kind != TEOF)
    {
        node *n = stmt();
        if (n)
            roots[rootsc++] = n;
    }

    for (i = 0; i < symsc; i++)
    {
        sym *s = &syms[i];
        if (!s->extrn)
            continue;
        for (j = 0; j < symsc; j++)
        {
            sym *g = &syms[j];
            if (g == s || g->extrn)
                continue;
            if (strcmp(g->name, s->name) != 0)
                continue;
            s->arr = g->arr;
            s->arrsize = g->arrsize;
            s->local = 0;
            break;
        }
    }

    if (foutbin)
    {
        println("use32");
        println("org 0x7E00");
    }
    else
    {
        println("format PE");
        println("entry F.main");
    }

    for (i = 0; i < rootsc; i++)
        genstmt(*roots[i]);

    if (!fnostd)
        println("include '%s/bstd.asm'", selfdir);

    if (incdirsc > 0)
    {
        for (i = 0; i < getinc(incfiles); i++)
        {
            char path[256];
            strncpy(path, incfiles[i], 255);
            path[255] = '\0';

            for (j = 0; path[j]; j++)
                if (path[j] == '\\')
                    path[j] = '/';

            println("include '%s'", path);
        }
    }

    for (i = 0; i < rootsc; i++)
    {
        node *r = roots[i];

        if (r->kind != NVAR || r->s->local)
            continue;

        if (!data && !foutbin)
        {
            println("section '.data' data readable writable");
            data = 1;
        }

        if (r->s->arr)
        {
            int count = r->s->arrsize;
            int init = 0;

            for (j = 0; j < r->argc && j < count; j++)
            {
                if (r->args[j]->kind == NNUM && r->args[j]->val != 0)
                {
                    init = 1;
                    break;
                }
            }

            if (!init)
            {
                println("\t%s rd %d", r->s->name, count);
                continue;
            }

            fprintf(outasm, "\t%s dd ", r->s->name);
            for (j = 0; j < count; j++)
            {
                if (j)
                    fprintf(outasm, ", ");
                if (j < r->argc && r->args[j]->kind == NNUM)
                    fprintf(outasm, "%d", r->args[j]->val);
                else
                    fprintf(outasm, "0");
            }
            fprintf(outasm, "\n");
            continue;
        }
        println("\t%s dd %d", r->s->name, r->val);
    }

    for (i = 0; i < nodesc; i++)
    {
        node n = nodes[i];
        if (n.kind == NSTR)
        {
            fprintf(outasm, "S.%d db '", n.strid);

            for (j = 0; n.str[j]; j++)
            {
                char c = n.str[j];
                if (c < 32 || c > 126)
                    fprintf(outasm, "', %d, '", c);
                else
                    fputc(c, outasm);
            }
            fprintf(outasm, "', 0\n");
        }
    }

    if (!fnostd)
    {
        println("section '.idata' import data readable writable");
        println("\tlibrary kernel32, 'kernel32.dll'");
        println("\timport kernel32, \\ ");
        println("\t\tCreateFile, 'CreateFileA', \\");
        println("\t\tGetStdHandle, 'GetStdHandle', \\");
        println("\t\tReadFile, 'ReadFile', \\");
        println("\t\tWriteFile, 'WriteFile', \\");
        println("\t\tCloseHandle, 'CloseHandle', \\");
        println("\t\tCreateDirectoryA, 'CreateDirectoryA'");
    }
}

int main(int argc, char **argv)
{
    char *inname = NULL;
    char *outname = NULL;
    char asmfilen[256];
    char cmd[512];
    char *p;
    int i;

    #ifdef _WIN32
        GetModuleFileNameA(NULL, selfdir, 256);
        p = strrchr(selfdir, '\\');
        if (p)
            *p = '\0';
    #endif

    for (i = 1; i < argc; i++)
    {
        if (strcmp(argv[i], "-o") == 0)
        {
            i++;
            outname = argv[i];
        }
        else if (strcmp(argv[i], "-c") == 0)
            foutbin = 1;
        else if (strcmp(argv[i], "-nostd") == 0)
            fnostd = 1;
        else if (strcmp(argv[i], "-s") == 0)
            foutasm = 1;
        else if (strcmp(argv[i], "-include") == 0)
        {
            i++;
            strncpy(incdirs[incdirsc], argv[i], 255);
            incdirs[incdirsc++][255] = '\0';
        }
        else if (!inname)
            inname = argv[i];
    }

    infile = fopen(inname, "r");
    if (!infile)
    {
        printf("could not open %s\n", inname);
        return 1;
    }

    srcsize = (int)fread(src, 1, 65536 - 1, infile);
    src[srcsize] = '\0';
    fclose(infile);

    sprintf(asmfilen, "%s.asm", outname);
    outasm = fopen(asmfilen, "w");

    tknz();
    parse();

    fclose(outasm);

    sprintf(cmd, "fasm %s %s", asmfilen, outname);
    system(cmd);

    if (!foutasm)
        remove(asmfilen);

    return 0;
}
