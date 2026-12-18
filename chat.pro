TEMPLATE = subdirs

SUBDIRS = server \
          client

# server 与 client 之间没有编译依赖，可并行构建
CONFIG += ordered