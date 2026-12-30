/*
 *    HardInfo - Displays System Information
 *    Copyright (C) 2003-2007 L. A. F. Pereira <l@tia.mat.br>
 *
 *    This program is free software; you can redistribute it and/or modify
 *    it under the terms of the GNU General Public License as published by
 *    the Free Software Foundation, version 2 or later.
 *
 *    This program is distributed in the hope that it will be useful,
 *    but WITHOUT ANY WARRANTY; without even the implied warranty of
 *    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *    GNU General Public License for more details.
 *
 *    You should have received a copy of the GNU General Public License
 *    along with this program; if not, write to the Free Software
 *    Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301 USA
 */
/*
 * This is only used to compute sensor values, hence the only variable supported is '@'.
 * The '`' operator (ln(x)) is not available, nor multi-line formulas.
 */

#include <glib.h>
#include <string.h>
#include <stdio.h>
#include <ctype.h>
#include <math.h>

#include "expr.h"
#include "config.h"

#define UNARY_MINUS_OP '~'
#define UNARY_PLUS_OP  '!'

static MathToken *new_operator(gchar op)
{
    MathToken *t = g_new0(MathToken, 1);

    t->val.op = op;
    t->type = TOKEN_OPERATOR;	/* operator */

    return t;
}

static MathToken *new_variable(gchar var)
{
    MathToken *t = g_new0(MathToken, 1);

    t->val.op = '@';
    t->type = TOKEN_VARIABLE;	/* variable */

    return t;
}

static MathToken *new_value(gfloat value)
{
    MathToken *t = g_new0(MathToken, 1);

    t->val.value = value;
    t->type = TOKEN_VALUE;	/* value */

    return t;
}

static inline gboolean is_unary_operator(gchar operation)
{
    return operation == UNARY_MINUS_OP || operation == UNARY_PLUS_OP;
}

static inline gint priority(char operation)
{
    switch (operation) {
    case UNARY_MINUS_OP:
    case UNARY_PLUS_OP:
	return 4;
    case '^':
	return 3;
    case '*':
    case '/':
	return 2;
    case '+':
    case '-':
	return 1;
    case '(':
	return 0;
    }

    return 0;
}

GSList *math_infix_to_postfix(GSList * infix)
{
    MathToken *stack[500];
    GSList *stack_nodes[500];
    gint t_sp = 0;

    GSList *postfix = NULL, *p;

    for (p = infix; p; p = p->next) {
	MathToken *t = (MathToken *) p->data;

	if (t->type == TOKEN_OPERATOR && t->val.op == '(') {
	    if (t_sp >= (gint)G_N_ELEMENTS(stack) - 1) {
		g_slist_free(postfix);
		return NULL;
	    }
	    stack[++t_sp] = t;
	    stack_nodes[t_sp] = p;
	} else if (t->type == TOKEN_OPERATOR && t->val.op == ')') {
	    while (t_sp > 0 && stack[t_sp]->val.op != '(') {
		postfix = g_slist_append(postfix, stack[t_sp--]);
	    }
	    if (t_sp > 0) {
		g_free(stack[t_sp]);
		if (stack_nodes[t_sp])
		    stack_nodes[t_sp]->data = NULL;
		t_sp--;
	    }
	    g_free(t);
	    p->data = NULL;
	} else if (t->type != TOKEN_OPERATOR) {
	    postfix = g_slist_append(postfix, t);
	} else {
	    while (t_sp > 0 && stack[t_sp]->val.op != '(' &&
		   (priority(t->val.op) < priority(stack[t_sp]->val.op) ||
		    (priority(t->val.op) == priority(stack[t_sp]->val.op) &&
		     !is_unary_operator(t->val.op))))
		postfix = g_slist_append(postfix, stack[t_sp--]);
	    if (t_sp >= (gint)G_N_ELEMENTS(stack) - 1) {
		g_slist_free(postfix);
		return NULL;
	    }
	    stack[++t_sp] = t;
	    stack_nodes[t_sp] = p;
	}
    }

    while (t_sp > 0)
	postfix = g_slist_append(postfix, stack[t_sp--]);
	
    return postfix;
}

static inline gfloat __result(gfloat op1, gfloat op2, gchar operation)
{
    switch (operation) {
    case '^':
	return powf(op1, op2);
    case '+':
	return op1 + op2;
    case '-':
	return op1 - op2;
    case '/':
	return op1 / op2;
    case '*':
	return op1 * op2;
    }

    return 0;
}

gfloat math_postfix_eval(GSList * postfix, gfloat at_value)
{
    GSList *p;
    gfloat stack[500];
    gint sp = 0;

    if (!postfix)
        return 0.0f;

    memset(stack, 0, sizeof(stack));

    for (p = postfix; p; p = p->next) {
	MathToken *t = (MathToken *) p->data;

	if (!t)
	    return 0.0f;

	if (t->type == TOKEN_VARIABLE) {
	    if (sp >= (gint)G_N_ELEMENTS(stack) - 1)
		return 0.0f;
	    stack[++sp] = at_value;
	} else if (t->type == TOKEN_VALUE) {
	    if (sp >= (gint)G_N_ELEMENTS(stack) - 1)
		return 0.0f;
	    stack[++sp] = t->val.value;
	} else if (is_unary_operator(t->val.op)) {
	    if (sp < 1)
		return 0.0f;
	    if (t->val.op == UNARY_MINUS_OP)
		stack[sp] = -stack[sp];
	} else {
	    gfloat op1, op2;

	    if (sp < 2)
		return 0.0f;
	    op2 = stack[sp--];
	    op1 = stack[sp];
	    
	    stack[sp] = __result(op1, op2, t->val.op);
	}
    }
    
    return sp == 1 ? stack[sp] : 0.0f;
}

GSList *math_string_to_infix(gchar * string)
{
    GSList *infix = NULL;
    gchar *expr = string;
    enum { EXPR_START, EXPECT_OPERAND, EXPECT_OPERATOR } state = EXPR_START;
    gint depth = 0;

    if (!expr)
        return NULL;

    for (; *expr; expr++) {
	if (*expr == '(') {
	    if (state == EXPECT_OPERATOR)
		goto invalid;
	    depth++;
	    state = EXPR_START;
	    infix = g_slist_append(infix, new_operator(*expr));
	} else if (*expr == ')') {
	    if (!depth || state != EXPECT_OPERATOR)
		goto invalid;
	    depth--;
	    infix = g_slist_append(infix, new_operator(*expr));
	} else if (strchr("+-/*^", *expr)) {
	    if ((*expr == '-' || *expr == '+') && state != EXPECT_OPERATOR) {
		/* Unary signs bind tighter than binary operators. */
		infix = g_slist_append(infix,
		    new_operator(*expr == '-' ? UNARY_MINUS_OP : UNARY_PLUS_OP));
	    } else if (state != EXPECT_OPERATOR) {
		goto invalid;
	    } else {
		infix = g_slist_append(infix, new_operator(*expr));
	    }
	    state = EXPECT_OPERAND;
	} else if (*expr == '@') {
	    if (state == EXPECT_OPERATOR)
		goto invalid;
	    infix = g_slist_append(infix, new_variable(*expr));
	    state = EXPECT_OPERATOR;
	} else if (g_ascii_isdigit((unsigned char)*expr) ||
		   (*expr == '.' && g_ascii_isdigit((unsigned char)expr[1]))) {
	    gchar value[32], *v = value;
	    gfloat floatval = 0;
	    gboolean decimal = FALSE;

	    if (state == EXPECT_OPERATOR)
		goto invalid;
	    do {
		if (v >= value + sizeof(value) - 1)
		    goto invalid;
		if (*expr == '.')
		    decimal = TRUE;
		*v++ = *expr++;
	    } while (g_ascii_isdigit((unsigned char)*expr) ||
		     (*expr == '.' && !decimal));
	    expr--;
	    *v = '\0';

	    floatval = (gfloat)g_ascii_strtod(value, NULL);

	    infix = g_slist_append(infix, new_value(floatval));
	    state = EXPECT_OPERATOR;
	} else if (!g_ascii_isspace((unsigned char)*expr)) {
	    g_print("Invalid token: [%c][%d]\n", *expr, *expr);
	    goto invalid;
	}
    }

    if (depth || state != EXPECT_OPERATOR)
	goto invalid;
    return infix;

invalid:
    math_infix_free(infix, TRUE);
    return NULL;
}

void math_infix_free(GSList * infix, gboolean free_tokens)
{
    GSList *p;

    if (!free_tokens)
	for (p = infix; p; p = g_slist_delete_link(p, p));
    else
	for (p = infix; p; p = g_slist_delete_link(p, p)) {
	    MathToken *t = (MathToken *) p->data;
	    g_free(t);
	}
}

GSList *math_string_to_postfix(gchar * string)
{
    GSList *infix;
    GSList *postfix;

    infix = math_string_to_infix(string);
    if (!infix)
	return NULL;

    postfix = math_infix_to_postfix(infix);
    math_infix_free(infix, postfix == NULL);

    return postfix;
}

gfloat math_string_eval(gchar * string, gfloat at_value)
{
    GSList *postfix;
    gfloat val;

    postfix = math_string_to_postfix(string);
    val = math_postfix_eval(postfix, at_value);
    math_postfix_free(postfix, TRUE);

    return val;
}

#ifdef MATH_TEST
int main(void)
{
    GSList *postfix;

    gchar *expr = "0.9*(@+(5.2*0.923+3*(2.0)))";

    postfix = math_string_to_postfix(expr);
    g_print("%s = %f (must be 18.71964)\n", expr,
	    math_postfix_eval(postfix, 10));
    math_postfix_free(postfix, TRUE);

    return 0;
}
#endif
