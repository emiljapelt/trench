%{
open Absyn
open Lexing
open Flags
open Exceptions
open Helpers
open Notes

let string_to_field s = match s with
  | "empty" -> StringSet.empty
  | "all" -> StringSet.of_list(Notes.compiler_notes.properties |> StringMap.bindings |> List.map fst)
  | _ -> (match StringMap.find_opt s Notes.compiler_notes.properties with
    | Some (StaticProperty,_)
    | Some (ComputedProperty _,_) -> StringSet.singleton s
    | Some (CompoundProperty set,_) -> set
    | None -> raise_failure ("Unknown field value: "^s)
  )

let string_to_resource s = match StringMap.find_opt s Notes.compiler_notes.resources with
  | Some r -> r
  | None -> raise_failure ("Unknown resource value: "^s)


(*type var_name_generator = { mutable next : int }
let vg = ( {next = 0;} )
let new_var () =
  let number = vg.next in
  let () = vg.next <- vg.next+1 in
  Int.to_string number*)

(*let themes ts =
  if List.is_empty ts || List.exists (fun t -> StringSet.mem t compile_flags.themes) ts 
  then ()
  else raise_failure ("Attempt to access a feature of an inactive theme: " ^ (String.concat ", " ts))*)

let features fs = 
  if List.for_all (fun f -> StringSet.mem f compile_flags.features) fs
  then ()
  else raise_failure ("Attempt to access an inactive feature: " ^ (String.concat ", " fs))

%}
%token <int> CSTINT
%token <string> NAME
%token <string> RESOURCE_NAME
%token <string> FIELD_PROP
%token LPAR RPAR LBRACE RBRACE LBRAKE RBRAKE
%token PLUS MINUS TIMES EQ NEQ LT GT LTEQ GTEQ EQEQ
%token LOGIC_AND LOGIC_OR FSLASH BSLASH PCT EXCLAIM
%token COMMA SEMI COLON EOF
%token QMARK PLUSPLUS MINUSMINUS
%token IF ELSE IS REPEAT WHILE CONTINUE BREAK LET CONST TYPE ASM
%token GOTO RARROW ANY
%token NORTH EAST SOUTH WEST
%token L_SHIFT R_SHIFT
%token RETURN NULL
%token TIMES_EQ MINUS_EQ PLUS_EQ L_SHIFT_EQ R_SHIFT_EQ
%token DOT DOTDOT PIPE

// Precedence and assosiativity inspired by https://en.cppreference.com/w/c/language/operator_precedence.html

/*Low precedence*/
%left RARROW
%right QMARK COLON
%left LOGIC_OR
%left LOGIC_AND
%left EQEQ NEQ IS ANY
%left GT LT GTEQ LTEQ
%left L_SHIFT R_SHIFT
%left PLUS MINUS 
%left TIMES FSLASH PCT
%right UNARY
%left LPAR
%left PLUSPLUS MINUSMINUS LBRAKE DOT
//%right RND
/*High precedence*/

%start main
%type <Absyn.file> main

%start main_expression
%type <Absyn.expression> main_expression
%%

%public seperated_or_empty(S,C):
  | {[]}
  | C  {[$1]}
  | C S {[$1]}
  | C S seperated(S,C) {$1::$3}
;

%public seperated(S,C):
  | C  {[$1]}
  | C S {[$1]}
  | C S seperated(S,C) {$1::$3}
;

main:
  stmt* EOF     { (File($1, 0)) }
;

main_expression:
  expression EOF { $1 }
;

simple_typ:
  | NAME { TE_Identifier $1 }
  | typ LPAR seperated_or_empty(COMMA, typ) RPAR { TE_Func($1, $3) }
  | LBRAKE seperated(COMMA, tuple_type_element) RBRAKE { TE_Tuple $2 }
;

tuple_type_element:
  | typ       { ($1, None) }
  | NAME COLON typ  { ($3, Some $1) }
;

typ:
  | typ LBRAKE expression RBRAKE { TE_Array($1,$3) }
  | simple_typ { $1 }
;

block:
  LBRACE stmt* RBRACE    { Block $2 }
;

const_expr:
  | CSTINT        { Int $1 }
  | NULL          { Null }
  | direction     { Direction $1 }
  | FIELD_PROP    { Field(string_to_field $1) }
  | RESOURCE_NAME { Resource(string_to_resource $1) }
;

simple_expression:
  | simple_expr { Expr($1, $symbolstartpos.pos_lnum) }
;

simple_expr:
  | const_expr                              { $1 }
  | QMARK                                   { features ["random"] ; Random }
  | NAME                                    { features ["memory"] ; IdentifierAccess $1 }
  | LBRAKE seperated_or_empty(COMMA, struct_element) RBRAKE { StructureLiteral $2 }
  | ASM COLON typ LBRACE asm+ RBRACE  { features ["asm"] ; ASM ($3, $5) }
  | LPAR expr RPAR                          { $2 }
;

asm:
  | CSTINT { I $1 }
  | MINUS CSTINT { I (-$2) }
  | NAME COLON { Label ($1) }
  | NAME { ProgramRep.string_to_instruction $1 }
  | GOTO { Instr_GoTo }
  | IF { Instr_GoToIf }
;

struct_element: 
  | expression              { StructureElement(None, $1) }
  | NAME COLON expression   { StructureElement(Some $1, $3) }
  | DOTDOT expression       { SpreadElement $2 }
;


/* Position is based on the first char, so in parentheses the first parentheses determins the expressions position... Creating bad errors*/
expression:
  | expr { Expr($1,$symbolstartpos.pos_lnum) }
;

expr:
  | simple_expr                             { $1 }
  | expression LBRAKE range RBRAKE          { features ["memory"] ; IndexAccess($1,$3) }
  | expression DOT NAME                     { features ["memory"] ; TupleAccess($1,$3) }
  | MINUS expression                        { Binary_op (Minus, Expr(Int 0, $symbolstartpos.pos_lnum), $2) }  %prec UNARY
  | EXCLAIM expression                      { Unary_op (Negate, $2) } %prec UNARY
  | expression binop expression             { Binary_op ($2, $1, $3) }
  | BSLASH typ COLON LPAR seperated_or_empty(COMMA,func_arg) RPAR block          { features ["func"] ; Func{ data = ($2, $5, Stmt($7,$symbolstartpos.pos_lnum)); cache_key = cache_key (); closure = None} }
  | BSLASH LPAR seperated_or_empty(COMMA,func_arg) RPAR block              { features ["func";"sugar"] ; Func{ data = (TE_Identifier "int", $3, Stmt($5,$symbolstartpos.pos_lnum)); cache_key = cache_key (); closure = None} }
  | BSLASH typ COLON LPAR seperated_or_empty(COMMA,func_arg) RPAR RARROW expression   { features ["func";"sugar"] ; Func{ data = ($2, $5, Stmt(Return $8,$symbolstartpos.pos_lnum)); cache_key = cache_key (); closure = None} }
  | BSLASH LPAR seperated_or_empty(COMMA,func_arg) RPAR RARROW expression       { features ["func";"sugar"] ; Func{ data = (TE_Identifier "int", $3, Stmt(Return $6,$symbolstartpos.pos_lnum)); cache_key = cache_key (); closure = None} }
  | expression QMARK expression COLON expression      { features ["control";"sugar"] ; Ternary($1,$3,$5) }
  | PLUSPLUS expression                    { features ["sugar"] ; Increment($2, true)} 
  | expression PLUSPLUS                    { features ["sugar"] ; Increment($1, false)}
  | MINUSMINUS expression                  { features ["sugar"] ; Decrement($2, true)} 
  | expression MINUSMINUS                  { features ["sugar"] ; Decrement($1, false)}
  | expression LPAR seperated_or_empty(COMMA, expression) RPAR { Call($1, $3) }
  | PIPE expression PIPE            { SizeOf $2 }
;

range:
  | expression                    { Index $1 }
  | DOTDOT                        { Range(None, None) }
  | DOTDOT expression             { Range(None, Some $2) }
  | expression DOTDOT             { Range(Some $1, None) }
  | expression DOTDOT expression  { Range(Some $1, Some $3) }
;

func_arg:
  | NAME COLON typ { ($3,$1) }
;

%inline binop:
  | LOGIC_AND   { And }
  | LOGIC_OR    { Or  }
  | EQEQ        { Equal  }
  | NEQ         { NotEqual }
  | LTEQ        { LessOrEqual }
  | LT          { Less  }
  | GTEQ        { GreaterOrEqual }
  | GT          { Greater }
  | PLUS        { Plus }
  | TIMES       { Times }
  | MINUS       { Minus }
  | FSLASH      { Divide }
  | PCT         { Remainder }
  | L_SHIFT     { LeftShift }
  | R_SHIFT     { RightShift }
  | IS          { IsCompare }
  | ANY         { AnyCompare }
;

stmt:
  | stmt1 { $1 }
  | stmt2 { $1 }
;

stmt2:
  stmt2_inner { Stmt($1,$symbolstartpos.pos_lnum) }
;
stmt2_inner:
  | IF simple_expression stmt1 ELSE stmt2         { features ["control"] ; If ($2, $3, $5) }
  | IF simple_expression stmt1                    { features ["control"] ; If ($2, $3, Stmt(Block [], $symbolstartpos.pos_lnum)) }
  | IF simple_expression alt+                     { features ["control"; "sugar"] ; IfIs($2, $3, None)}
  | IF simple_expression alt+ ELSE stmt2          { features ["control"; "sugar"] ; IfIs($2, $3, Some $5) }
;

/* No unbalanced if-else */
stmt1:
  stmt1_inner { Stmt($1,$symbolstartpos.pos_lnum) }
;
stmt1_inner: 
  | block                                          { $1 }
  | declaration SEMI                               { $1 }
  | assignment SEMI                                { $1 }
  | expression SEMI                                { ExprStmt $1}
  | IF simple_expression stmt1 ELSE stmt1          { features ["control"] ; If ($2, $3, $5) }
  | IF simple_expression alt+ ELSE stmt1           { features ["control"; "sugar"] ; IfIs($2, $3, Some $5) }
  | WHILE simple_expression stmt1                  { features ["loops"] ; While($2,$3,None) }
  | WHILE simple_expression COLON LPAR iterator RPAR stmt1     { features ["loops"; "sugar"] ; While($2,$7,Some(Stmt($5,$symbolstartpos.pos_lnum))) }
  | BREAK SEMI                                { features ["loops"] ; Break }
  | CONTINUE SEMI                             { features ["loops"] ; Continue }
  | GOTO NAME SEMI                            { GoTo $2 }
  | NAME COLON                                { Label $1 }
  // Could this be more flexible?
  | REPEAT simple_expression stmt1            { features ["loops"] ; Repeat(Some $2, $3) }
  | REPEAT block                              { features ["loops"] ; Repeat(None, Stmt($2, $symbolstartpos.pos_lnum)) }
  | RETURN expression SEMI                    { features ["func"] ; Return $2 }
;

alt:
  | IS seperated(COMMA, alt_expr) COLON stmt1   { ($2,$4) }
;

alt_expr:
  | simple_expression { (None, $1) }
  | binop expression { features ["experimental"] ; (Some $1, $2)}
;

iterator:
  | block { $1 }
  | assignment { $1 }
  | expression { ExprStmt $1 }
;

assignment:
  | expression EQ expression          { features ["memory"] ; Assign ($1, $3) }
  | expression PLUS_EQ expression     { features ["memory"; "sugar"] ; Assign ($1, Expr(Binary_op(Plus, $1, $3), $symbolstartpos.pos_lnum)) }
  | expression MINUS_EQ expression    { features ["memory"; "sugar"] ; Assign ($1, Expr(Binary_op(Minus, $1, $3), $symbolstartpos.pos_lnum)) }
  | expression TIMES_EQ expression    { features ["memory"; "sugar"] ; Assign ($1, Expr(Binary_op(Times, $1, $3), $symbolstartpos.pos_lnum)) }
  | expression L_SHIFT_EQ expression  { features ["memory"; "sugar"] ; Assign ($1, Expr(Binary_op(LeftShift, $1, $3), $symbolstartpos.pos_lnum)) }
  | expression R_SHIFT_EQ expression  { features ["memory"; "sugar"] ; Assign ($1, Expr(Binary_op(RightShift, $1, $3), $symbolstartpos.pos_lnum)) }
;

declaration:
  | LET NAME COLON typ                { features ["memory"] ; Declare($4,$2) }
  | LET NAME COLON typ EQ expression  { features ["memory"] ; DeclareAssign(Some $4, $2, $6) }
  | LET NAME EQ expression        { features ["memory"; "sugar"] ; DeclareAssign(None, $2, $4) }
  | CONST NAME EQ expression      { features ["memory"] ; DeclareConst($2, $4) }
  | TYPE NAME EQ typ              { DeclareType($4, $2) }
;

direction:
  | NORTH { North }
  | EAST  { East  }
  | SOUTH { South }
  | WEST  { West }
;