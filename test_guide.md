# MyShell - Sample Data and Test Guide

## 1. Sample files
- fruits.txt: Danh sach trai cay.
- note1.txt, note2.txt, note10.txt: Kiem thu wildcard.
- demo.log: Du lieu log.
- test_commands.txt: Danh sach lenh kiem thu.

## 2. Test cases

### File and directory
- pwd
- ls
- cat fruits.txt

### Pipe
- cat fruits.txt | wc -l
- cat fruits.txt | grep ap
- cat fruits.txt | grep ap | wc -l

### Redirection
- echo "dong 1" > out.txt
- echo "dong 2" >> out.txt
- cat < out.txt

### Quotes
- echo a     b
- echo "a     b"
- echo 'a     b'

### Command substitution
- echo "Dang o: `pwd`"
- echo 'Dang o: `pwd`'

### Wildcard
- echo note*.txt
- echo note?.txt
- echo *.log
- echo "*.txt"
- echo '*.txt'

### Background process
- sleep 5 &
- ps

### Error handling
- lenh_khong_ton_tai
- cat < khong_co_file.txt
