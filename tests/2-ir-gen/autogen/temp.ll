; ModuleID = 'cminus'
source_filename = "/home/zj1234/compiler/lab2/USTC-Compiler-Engineering-2025/tests/2-ir-gen/autogen/testcases/lv1/negidx_intfuncall.cminus"

declare i32 @input()

declare void @output(i32)

declare void @outputFloat(float)

declare void @neg_idx_except()

define i32 @test() {
label_entry:
  %op0 = sub i32 2, 3
  %op1 = icmp sge i32 %op0, 0
  br i1 %op1, label %label2, label %label3
label2:                                                ; preds = %label_entry, %label3
  ret i32 2
label3:                                                ; preds = %label_entry
  call void @neg_idx_except()
  br label %label2
}
define void @main() {
label_entry:
  br label %label0
label0:                                                ; preds = %label_entry
  %op1 = sub i32 2, 3
  %op2 = icmp sge i32 %op1, 0
  br i1 %op2, label %label3, label %label4
label3:                                                ; preds = %label0, %label4
  br label %label5
label4:                                                ; preds = %label0
  call void @neg_idx_except()
  br label %label3
label5:                                                ; preds = %label3
  ret void
}
