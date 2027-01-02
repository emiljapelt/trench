open Absyn
open ProgramRep
open Helpers

let features fs = 
  List.for_all (fun f -> StringSet.mem f !State.features) fs

let syscall_func ret args addr =
  Expr(ASM(TE_Func(TE_Type ret, List.map (fun a -> TE_Type a) args), [Instr_Place; I(addr)]),0)

let syscall_const typ args addr =
  Expr(ASM(TE_Type typ, (args |> List.map (fun i -> [Instr_Place;I(i)]) |> List.flatten) @ [Instr_Place;I(addr);Instr_Place;I(List.length args);Instr_Call]), 0)

  
let structure elements = StructureLiteral(List.map (fun (n,e) -> StructureElement(Some n, Expr(e,0))) elements)

let builtin_types = [
  Type("int", T_Int);
  Type("dir", T_Dir);
  Type("resource", T_Resource);
  Type("field", T_Field);
]
  
let generate_initial_scope () : identifier list = []
  (*let builtins = builtins () in
  let meta = generate_meta_builtin builtins in
  let builtins = (meta :: builtins) 
    |> List.filter (fun b -> themes b.themes && features b.features) in
  List.map (fun b -> Const(b.name, Expr(b.expr,0))) builtins
  *)  

let get_syscalls () = [
  Const("set_color", syscall_func (T_Int) [T_Array(T_Int, 2); T_Int; T_Int] (-1));
  Const("set_symbol", syscall_func (T_Int) [T_Array(T_Int, 2); T_Int] (-2));
  Const("render", syscall_func (T_Int) [T_Int] (-3));
  Const("kill_entity", syscall_func (T_Int) [T_Int] (-4));
  Const("spend_actions", syscall_func (T_Int) [T_Int] (-5));
  Const("feed", syscall_func (T_Int) [T_Int] (-6));
  Const("register_player_event", syscall_func (T_Int) [T_Int; T_Int] (-7));
  Const("cancel_this_event", syscall_func (T_Int) [] (-8));
  Const("move_entity", syscall_func (T_Int) [T_Int;T_Int;T_Int] (-9));
  (* -10 and -11 should not be called willy nilly *)
  Const("x", syscall_const T_Int [] (-12));
  Const("y", syscall_const T_Int [] (-13));
  Const("field_get_first_vehicle", syscall_func (T_Int) [T_Int; T_Int] (-14));
  Const("field_has_enemy", syscall_func (T_Int) [T_Int; T_Int; T_Int] (-15));
  Const("field_has_ally", syscall_func (T_Int) [T_Int; T_Int; T_Int] (-16));
  Const("field_properties", syscall_func (T_Field) [T_Int; T_Int; T_Int] (-17));
  Const("id", syscall_const T_Int [] (-18));
  Const("place_tile", syscall_func (T_Int) [T_Int; T_Int; T_Int] (-19));
  Const("round", syscall_const T_Int [] (-20));
  Const("actions", syscall_const T_Int [] (-21));
]
