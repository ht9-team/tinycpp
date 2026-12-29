%:define RAW(x) %:x
%:define CAT(x,y) x %:%: y
%:if not (1 and 2) or (1 bitand 3) not_eq 1
%:error invalid alternative tokens
%:endif
int main() <%
    int CAT(ar,ray)<:2:> = <% 1, 2 %>;
    int n = array<:0:> bitor array<:1:>;
    n xor_eq 6;
    n and_eq 7;
    n or_eq 8;
    if (n not_eq 13 or (n xor 1) not_eq 12) return 1;
    if ((compl 0) not_eq -1 or not (true and true)) return 2;
    const char *text = RAW(and);
    const char *bracket = RAW(<:);
    return text[0] != 'a' || text[2] != 'd' || bracket[0] != '<' || bracket[1] != ':';
%>
