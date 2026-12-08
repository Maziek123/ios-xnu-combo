/*
 * fcnames: what a .metallib's air.function_constants declares, and whether a
 * by-name lookup -- the one userland/op2mtl/op2mtl.c's fc_index_by_name() does --
 * finds it (2026-12-06).
 *
 *   fcnames FILE.metallib FUNCTION [NAME...]
 *
 * Prints every declared constant (name, index, type) and then, for each NAME,
 * "found <index>" or "NOT FOUND". With no NAME, only the list.
 *
 * Why: iOS 15's CoreAnimation hands OP2Metal its specialisation values with
 * setConstantValue:type:atIndex: by NAME (fc_texture_function, fc_generic, ...).
 * If the lookup silently fails, translate() leaves every constant unsupplied and
 * the shader takes its "not supplied" branch -- which draws nothing.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "nir_air.h"
#include "air_module.h"

static void *
readFile(const char *path, size_t *size)
{
   FILE *f = fopen(path, "rb");
   if (!f) {
      perror(path);
      exit(1);
   }
   fseek(f, 0, SEEK_END);
   long n = ftell(f);
   fseek(f, 0, SEEK_SET);
   void *p = malloc((size_t)n);
   if (!p || fread(p, 1, (size_t)n, f) != (size_t)n) {
      fprintf(stderr, "%s: short read\n", path);
      exit(1);
   }
   fclose(f);
   *size = (size_t)n;
   return p;
}

/* the same walk as fc_index_by_name() in userland/op2mtl/op2mtl.c */
static int
byName(struct air_module *m, const char *name)
{
   int found = -1;
   for (unsigned i = 0; m && i < m->num_named_md && found < 0; i++) {
      const struct air_named_md *n = &m->named_md[i];
      if (!n->name || strcmp(n->name, "air.function_constants"))
         continue;
      for (unsigned j = 0; j < n->num_ops && found < 0; j++) {
         const struct air_md *node = n->ops[j];
         if (!node || node->kind != AIR_MD_NODE)
            continue;
         bool match = false;
         for (unsigned k = 0; k < node->num_ops; k++) {
            const struct air_md *op = node->ops[k];
            if (!op)
               continue;
            const char *str = air_md_string(op);
            if (str && !strcmp(str, name))
               match = true;
            uint64_t v;
            if (match && op->kind == AIR_MD_VALUE && air_const_uint(op->value, &v)) {
               found = (int)v;
               break;
            }
         }
      }
   }
   return found;
}

int
main(int argc, char **argv)
{
   if (argc < 3) {
      fprintf(stderr, "usage: %s FILE.metallib FUNCTION [NAME...]\n", argv[0]);
      return 2;
   }
   size_t size;
   void *data = readFile(argv[1], &size);
   struct air_metallib lib;
   const char *err = NULL;
   if (!air_metallib_parse(NULL, data, size, &lib, &err)) {
      fprintf(stderr, "%s: %s\n", argv[1], err ? err : "not a metallib");
      return 1;
   }
   const struct air_metallib_function *fn = NULL;
   for (unsigned i = 0; i < lib.num_functions; i++)
      if (!strcmp(lib.functions[i].name, argv[2])) {
         fn = &lib.functions[i];
         break;
      }
   if (!fn) {
      fprintf(stderr, "%s: no function %s\n", argv[1], argv[2]);
      return 1;
   }
   struct air_module *m = air_module_read(NULL, fn->bitcode, fn->bitcode_size, &err);
   if (!m) {
      fprintf(stderr, "%s: %s\n", argv[2], err ? err : "module read failed");
      return 1;
   }
   printf("%s: %u named metadata\n", argv[2], m->num_named_md);
   for (unsigned i = 0; i < m->num_named_md; i++)
      printf("  named_md %s (%u ops)\n", m->named_md[i].name ? m->named_md[i].name : "-",
             m->named_md[i].num_ops);

   for (unsigned i = 0; i < m->num_named_md; i++) {
      const struct air_named_md *n = &m->named_md[i];
      if (!n->name || strcmp(n->name, "air.function_constants"))
         continue;
      printf("air.function_constants: %u entries\n", n->num_ops);
      for (unsigned j = 0; j < n->num_ops; j++) {
         const struct air_md *node = n->ops[j];
         if (!node) {
            printf("  [%u] null\n", j);
            continue;
         }
         printf("  [%u] kind %d ops %u:", j, (int)node->kind, node->num_ops);
         for (unsigned k = 0; k < node->num_ops; k++) {
            const struct air_md *op = node->ops[k];
            if (!op) {
               printf(" null");
               continue;
            }
            const char *s = air_md_string(op);
            uint64_t v;
            if (s)
               printf(" \"%s\"", s);
            else if (op->kind == AIR_MD_VALUE && air_const_uint(op->value, &v))
               printf(" %llu", (unsigned long long)v);
            else
               printf(" <kind %d>", (int)op->kind);
         }
         printf("\n");
      }
   }

   for (int i = 3; i < argc; i++)
      printf("by name %-24s -> %d\n", argv[i], byName(m, argv[i]));
   return 0;
}
