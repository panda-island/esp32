#include "Model.h"
#include <cassert>
#include <iostream>
int main(){
 Model m;assert(m.addPerson({"AABBCCDD","Alice",1}));assert(m.addPerson({"11223344","Bob",3}));
 assert(m.addItem({"01020304","Tool","Tools","",0}));assert(m.addItem({"05060708","Notebook","Books","",0}));
 assert(!m.addPerson({"01020304","Collision",3}));assert(!m.addItem({"AABBCCDD","Collision","Tools","",0}));
 assert(!m.addPerson({"99999999","Invalid",0}));
 assert(m.transact("missing","01020304",false,0,7)=="NO_USER");
 assert(m.transact("AABBCCDD","missing",false,0,7)=="UNKNOWN_ITEM");
 assert(m.transact("AABBCCDD","01020304",true,0,7)=="NOT_BORROWED");
 assert(m.transact("AABBCCDD","01020304",false,1800000000,7)=="BORROWED");
 assert(m.items[0].due==1800604800);assert(m.borrowed("AABBCCDD")==1);
 assert(m.transact("11223344","01020304",false,0,7)=="UNAVAILABLE");
 assert(m.transact("AABBCCDD","05060708",false,0,7)=="QUOTA_REACHED");
 assert(m.transact("11223344","01020304",true,0,7)=="WRONG_OWNER");assert(m.items[0].borrower=="AABBCCDD");
 assert(m.transact("AABBCCDD","01020304",true,0,7)=="RETURNED");assert(m.items[0].due==0);
 assert(m.transact("AABBCCDD","05060708",false,0,7)=="BORROWED");assert(m.items[1].due==0);
 assert(m.transact("AABBCCDD","05060708",false,0,7)=="UNAVAILABLE");
 std::cout<<"All model tests passed\n";
}
