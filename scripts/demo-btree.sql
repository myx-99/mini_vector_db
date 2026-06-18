drop table users;
create table users (id int unique, name char(32), age int, primary key(id));
insert into users values (1, "Alice", 22);
insert into users values (2, "Bob", 18);
select * from users;
