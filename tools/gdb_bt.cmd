set pagination off
set confirm off
set width 0
set env PATH D:\Qt\5.12.11\mingw73_64\bin;D:\Qt\Tools\mingw730_64\bin
set args --headless --port=9100
run
bt 30
info threads
thread apply all bt 6
kill
quit