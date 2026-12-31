/*	gas2nasm.c
	Copyright(C) 2004 H.Kawai, 2026~2027 yi_xi_yun. All rights reserved.
*/

#include <windows.h>
#include <stdarg.h>
#include <stdio.h>

typedef unsigned char UCHAR;
typedef unsigned int UINT;

static UCHAR *dest0_, *dest1_;

#define FLAG_t		0
#define FLAG_d		1
#define FLAG_b		2
#define FLAG_T		3
#define FLAG_D		4
#define FLAG_B		5
#define FLAG_a		6
#define FLAG_e		7
#define FLAG_no_extern	8
#define FLAG_i		9
#define FLAG_m      10

#define	NL			"\r\n"
#define	LEN_NL		2

#define SECTION_TEXT	0
#define SECTION_DATA	1
#define SECTION_BSS		2
#define SECTION_RDATA	3

struct STR_FLAGS {
	UCHAR opt[16];
};

struct stack_alloc {
	UCHAR ibuf[8 * 1024 * 1024];
	UCHAR pbuf[8 * 1024 * 1024]; //64位预处理用	
	UCHAR filename[1000];
	UCHAR obuf[8 * 1024 * 1024];
	UCHAR for_align[16];
};

UCHAR *readfile(UCHAR *name, UCHAR *b0, UCHAR *b1);
static void errout(UCHAR *s);
static void errout_s_NL(UCHAR *s, UCHAR *t);
static UCHAR *convmain(UCHAR *src0, UCHAR *src1, UCHAR *dest0, UCHAR *dest1, struct STR_FLAGS flags);
unsigned int GO_strlen(const UCHAR *s);

static UCHAR auto_detect_mode(UCHAR *src0, UCHAR *src1);
static UCHAR *preprocess(UCHAR *src0, UCHAR *src1, UCHAR *dst);

static void convparam32(UCHAR *p, int i);
static void convparam64(UCHAR *p, int i);
static void (*convparam)(UCHAR *p, int i);

#define GOLD_write_t	GOLD_write_b
#define GOLD_exit		ExitProcess


static char errflag = 0;

static UCHAR *param_p[6];

static const char *VERSION="gas2nasm 1.0 (20270101)" NL "Copyright(C) 2004 H.Kawai, 2027 yi_xi_yun." NL;

static const char *USAGE=	"Usage: gas2nasm [options] input.s [output.asm]" NL
							"       gas2nasm [options] -o output.asm input.s" NL
							"Options:" NL
							"  -h          Display this information." NL
					        "  -v          Display version information." NL
					        "  -o <file>   Place the output into <file>." NL
		//			        "  -a          Ignore .balign 2 in SECTION .text." NL
		//			        "  -t<N>       Align SECTION .text to N bytes after the header." NL
		//			        "  -d<N>       Align SECTION .data to N bytes after the header." NL
		//			        "  -b<N>       Align SECTION .bss  to N bytes after the header." NL
		//			        "  -T<N>       Replace [SECTION .text] with [SECTION .text align=N]." NL
		//			        "  -D<N>       Replace [SECTION .data] with [SECTION .data align=N]." NL
		//			        "  -B<N>       Replace [SECTION .bss]  with [SECTION .bss  align=N]." NL
		//			        "  -e          Expand _lib_execcmd (dedicated to OSASK)." NL
					        "  -no-extern  Remove EXTERN directives." NL
							"  -i          Inline-expand libc calls to remove library dependencies. (dedicated to 32-bit mode)" NL
							"  -m<32/64>   Select output file format as 32-bit mode or 64-bit mode." NL;

int inline_counter;
        

static UCHAR *derive_output(const UCHAR *input)
{
	size_t len = (size_t)GO_strlen(input);
	UCHAR *out = (UCHAR *)malloc(len + 5);
	char *dot, *sep1, *sep2, *sep;

	if (out == NULL)
		errout("out of memory!" NL);

	strcpy((char *)out, (const char *)input);

	dot  = strrchr((char *)out, '.');
	sep1 = strrchr((char *)out, '\\');
	sep2 = strrchr((char *)out, '/');
	sep  = (sep1 > sep2) ? sep1 : sep2;

	if (dot != NULL && dot > sep) {
		strcpy(dot, ".asm");
	} else {
		strcat((char *)out, ".asm");
	}
	return out;
}

static void usage_error(const char *msg)
{
	msgout("gas2nasm: error: ");
	msgout(msg);
	msgout(NL);
	msgout("Try 'gas2nasm -h' for more information." NL);
	GOLD_exit(2);
}
						
int main(int argc, char **argv){
	struct stack_alloc *pwork;
	UCHAR *src1, *outfilename;
	struct STR_FLAGS flags;
	int j, i, n_files = 0;
	UCHAR *files[2];
	const char *output_arg = NULL;

	for (j = 0; j < 16; j++)
		flags.opt[j] = 0;

	/* 参数解析 */
	for (i = 1; i < argc; i++) {
		UCHAR *arg = (UCHAR *)argv[i];

		if (arg[0] == '-' && arg[1] != '\0') {
			UCHAR *p = arg + 1;
			while (*p) {
				switch (*p) {
				case 'a':
					flags.opt[FLAG_a] = 1;
					p++;
					break;
				case 'e':
					flags.opt[FLAG_e] = 1;
					p++;
					break;
				case 'i':	/*新增：C库函数的内联展开*/
					flags.opt[FLAG_i] = 1;
					p++;
					break;
				case 'h':
					msgout(VERSION);
					msgout(USAGE);
					msgout(NL);
					return 0;
				case 'v':
					msgout(VERSION);
					msgout(NL);
					return 0;
				case 'o':
					p++;
					if (*p) {
						/* -oFILE 紧贴形式 */
						output_arg = (const char *)p;
						while (*p) p++;
					} else {
						/* -o FILE 分离形式 */
						if (++i >= argc)
							usage_error("-o requires an argument");
						output_arg = argv[i];
					}
					break;
				case 't': case 'd': case 'b':
				case 'T': case 'D': case 'B': {
					int fj;
					UCHAR *q;
					switch (*p) {
					case 't': fj = FLAG_t; break;
					case 'd': fj = FLAG_d; break;
					case 'b': fj = FLAG_b; break;
					case 'T': fj = FLAG_T; break;
					case 'D': fj = FLAG_D; break;
					default:  fj = FLAG_B; break;  /* 'B' */
					}
					p++;
					if (*p == '\0') {
						/* 分离形式：-T 4 */
						if (++i >= argc || argv[i][0] == '-')
							usage_error("-T/-D/-B/-t/-d/-b requires a numeric argument");
						param_p[fj] = (UCHAR *)argv[i];
						q = param_p[fj];
						while (*q >= '0' && *q <= '9') q++;
						flags.opt[fj] = q - param_p[fj];
						if (flags.opt[fj] == 0)
							usage_error("-T/-D/-B/-t/-d/-b requires a numeric argument");
						/* p 仍指向 '\0'，内层循环退出 */
					} else {
						/* 紧贴形式：-T4 */
						param_p[fj] = p;
						q = p;
						while (*q >= '0' && *q <= '9') q++;
						flags.opt[fj] = q - p;
						if (flags.opt[fj] == 0)
							usage_error("-T/-D/-B/-t/-d/-b requires a numeric argument");
						p = q;
					}
					break;
				}
				case 'm':
					if(strcmp(p,"m32")==0){
						flags.opt[FLAG_m]=32;
						p++;
						goto next;
					}
					if(strcmp(p,"m64")==0){
						flags.opt[FLAG_m]=64;
						p++;
						goto next;			
					}
					usage_error("unknown option");
				case 'n':
					if(strcmp(p,"no-extern")==0){
						flags.opt[FLAG_no_extern]=1;
						p++;
						goto next;
					}
					usage_error("unknown option");
				default:
					usage_error("unknown option");
				}
			}
		} else {
			if (n_files >= 2)
				usage_error("too many input files");
			files[n_files++] = arg;
		}
next:
		continue;
	}

	/* 参数组合校验 */
	if (n_files == 0)
		usage_error("no input file");

	if (output_arg != NULL) {
		if (n_files >= 2)
			usage_error("output file already specified");
		outfilename = (UCHAR *)output_arg;
	} else if (n_files == 2) {
		outfilename = files[1];
	} else {
		outfilename = derive_output(files[0]);
	}

	/* 分配 8MB 缓冲 */
	pwork = (struct stack_alloc *) malloc(sizeof (struct stack_alloc));
	if (pwork == NULL)
		errout("out of memory!" NL);

	src1 = readfile(files[0], pwork->ibuf, pwork->ibuf + sizeof (pwork->ibuf));
	
	/* NEW: 确保输入以 \n 结尾。
	 * 原 convmain 的解析逻辑假设每行以 \n 结尾，输入末尾无换行时，会拒绝处理。 */
	if(src1>pwork->ibuf && src1[-1]!=0x0a){
		fprintf(stdout, "gas2nasm: warning: no newline at end of file" NL);
		*src1++=0x0d; *src1++=0x0a;
	}
	/* 位数自动检测 */
	if(flags.opt[FLAG_m]==0){
		flags.opt[FLAG_m]=auto_detect_mode(pwork->ibuf, src1);
		fprintf(stdout, "gas2nasm: warning: bits information not specified; auto-detected: %d-bit" NL, flags.opt[FLAG_m]);
	}
	if(flags.opt[FLAG_m]==64 && flags.opt[FLAG_i]==1){
		flags.opt[FLAG_i]=0;
		fprintf(stdout, "gas2nasm: warning: option -i ignored in 64-bit mode" NL);
	}
	
	/* 调用convmain */
	if(flags.opt[FLAG_m]==64){
		convparam=convparam64;
		UCHAR *pre1 = preprocess(pwork->ibuf, src1, pwork->pbuf);
		src1 = convmain(pwork->pbuf, pre1, pwork->obuf, pwork->obuf + sizeof (pwork->obuf), flags);
	}
	else if(flags.opt[FLAG_m]==32){
		convparam=convparam32;
		src1 = convmain(pwork->ibuf, src1, pwork->obuf, pwork->obuf + sizeof (pwork->obuf), flags);
	}
	
	if (src1 == NULL)
		errout("output filebuf over!" NL);
	if (GOLD_write_t(outfilename, src1 - pwork->obuf, pwork->obuf))
		errout_s_NL("can't write file: ", outfilename);

	return errflag;	
}

/*自动位数检测*/
static UCHAR auto_detect_mode(UCHAR *src0, UCHAR *src1){
	UCHAR *p=src0;
	while(p<src1){
		if (strncmp(p,"pushl",5)==0 || strncmp(p,"popl",4)==0 || strncmp(p,"pushal",6)==0 || strncmp(p,"popal",5)==0 ||
			strncmp(p,"call\t*%e",8)==0){
			return 32;
		}
		if (strncmp(p,"%rax",4) ==0 || strncmp(p,"%rbx",4)==0 || strncmp(p,"%rcx",4) ==0 || strncmp(p,"%rdx",4)==0 ||
		    strncmp(p,"%rsi",4) ==0 || strncmp(p,"%rdi",4)==0 || strncmp(p,"%rbp",4) ==0 || strncmp(p,"%rsp",4)==0 ||
			strncmp(p,"%rip",4) ==0 || strncmp(p,"%r8",3) ==0 || strncmp(p,"%r10",4) ==0 || strncmp(p,"%r11",4)==0 ||
			strncmp(p,"%r12",4) ==0 || strncmp(p,"%r13",4)==0 || strncmp(p,"%r14",4) ==0 || strncmp(p,"%r15",4)==0 ||
			strncmp(p,"pushq",5)==0 || strncmp(p,"popq",4)==0 ){
			return 64;
		}
		p++;
	}
	return 32;
}

// 64位下，GCC生成句点开头的标签，这与nasm的本地标签不兼容，作替换 
static int is_sym_start(UCHAR c){
	return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}
static UCHAR *preprocess(UCHAR *src0, UCHAR *src1, UCHAR *dst){
	UCHAR *p = src0, *d = dst;
	while (p < src1) {
		if (*p == '"') {
			*d++ = *p++;
			while (p < src1 && *p != '"') {
				if (*p == '\\' && p + 1 < src1)
					*d++ = *p++;
				*d++ = *p++;
			}
			if (p < src1) *d++ = *p++;
			continue;
		}
		if (p + 2 < src1 && p[0] == '.' && p[1] == 'L' &&
		    ((p[2] >= '0' && p[2] <= '9') || (p[2] >= 'A' && p[2] <= 'Z'))) {
			if (d == dst || !is_sym_start(d[-1])) {
				memcpy(d, "__L__", 5);
				d += 5;
				p += 2;
				continue;
			}
		}
		if (p + 8 <= src1 && memcmp(p, ".refptr.", 8) == 0) {
			if (d == dst || !is_sym_start(d[-1])) {
				memcpy(d, "__refptr__", 10);
				d += 10;
				p += 8;
				continue;
			}
		}
		*d++ = *p++;
	}
	return d;
}



static void output(UINT l, UCHAR *s)
{
	if (l) {
		if (dest0_ + l >= dest1_)
			dest0_ = NULL;
		if (dest0_) {
			do {
				*dest0_++ = *s++;
			} while (--l);
		}
	}
	return;
}

static void outputf(const char *format, ...){
	char buf[512];
	va_list ap;
	size_t n;
	if(dest0_==NULL)return;
	va_start(ap,format);
	n=vsprintf(buf,format,ap);
	if(n>=sizeof(buf))n=sizeof(buf)-1;
	output(n,buf);
	va_end(ap);
}

void msgout0(int len, UCHAR *s)
{
	GOLD_write_t(NULL, len, s);
	return;
}


void msgout(UCHAR *s)
{
	GOLD_write_t(NULL, GO_strlen(s), s);
	return;
}

void errout(UCHAR *s)
{
	msgout(s);
	GOLD_exit(1);
}

void errout_s_NL(UCHAR *s, UCHAR *t)
{
	msgout(s);
	msgout(t);
	msgout(NL);
	GOLD_exit(1);
}

UCHAR *readfile(UCHAR *name, UCHAR *b0, UCHAR *b1)
{
	HANDLE h;
	int bytes, len = b1 - b0;
	h = CreateFileA((char *) name, GENERIC_READ, FILE_SHARE_READ,
		NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
	if (h == INVALID_HANDLE_VALUE)
		errout_s_NL("can't open file: ", name);
	if (ReadFile(h, b0, len, &bytes, NULL))
	CloseHandle(h);
	if (len == bytes)
		errout("input filebuf over!" NL);
	return b0 + bytes;
}

/* for w32 */

int GOLD_write_b(const UCHAR *name, int len, const UCHAR *p0)
/* 以二进制模式输出到文件 */
{
	HANDLE h;
	int ll = 0;
	if (name)
		h = CreateFileA((char *) name, GENERIC_WRITE, 0, NULL,
			CREATE_ALWAYS, FILE_ATTRIBUTE_ARCHIVE, 0);
	else
		h = GetStdHandle(STD_OUTPUT_HANDLE);
	if (h == INVALID_HANDLE_VALUE)
		goto err;
	if (len)
		WriteFile(h, p0, len, &ll, NULL);
	if (name)
		CloseHandle(h);
	if (ll != len)
		goto err;
	return 0;
err:
	return 1;
}
unsigned int GO_strlen(const UCHAR *s)
{
	const UCHAR *t = s;
	while (*s)
		s++;
	return s - t;
}

/* 被各个 gas2nask 变体包含 */
/*		Copyright(C) 2004 H.Kawai, 2026~2027 yi_xi_yun.   (KL-01) */
static UCHAR *checkparam(UCHAR *p);

static UCHAR *skipspace(UCHAR *p)
{
	while (*p <= ' ' && *p != '\n')
		p++;
	return p;
}

static UCHAR *getparam(UCHAR *p)
{
	if (*p != '\n') {
		do {
			p++;
		} while (*p != ',' && *p > ' ' && *p != ';');
	}
	return p;
}

static UCHAR *seek_token_end(UCHAR *s)
{
	while (*s != ':' && *s != '+' && *s > ' ' && *s != '(' && *s != '#' && *s != '*' && *s != '$'
			&& *s != ')' && *s != 0x22 && *s != ',' && *s != ';' && *s != '-')
		s++;
	return s;
}

//static UCHAR *opcmp(UCHAR *q, UCHAR *s)
//{
//	int i;
//	for (i = 0; i < 8; i++) {
//		if (q[i] == ' ' && (s[i] <= ' ' || s[i] == ';'))
//			goto match;
//		if (q[i] != s[i])
//			goto mismatch;
//	}
//	if (s[i] <= ' ' || s[i] == ';')
//		goto match;
//mismatch:
//	return NULL;
//match:
//	return skipspace(&s[i]);
//}

/*重写opcmp：取消8字符限制（为支持更长的指令） */
static UCHAR *opcmp(UCHAR *q, UCHAR *s){ 
	while(*q && *q!=' '){
		if(*q!=*s) goto mismatch;
		q++;s++;
	}
	if(*s<=' ' || *s==';')goto match;
mismatch:
	return NULL;
match:
	return skipspace(s);
}

/* NEW: 取消8字符限制后，寻找nasm指令不再是固定位置，要一个辅助函数 */
static UCHAR *tbl_nasm(UCHAR *p){
	while(*p && *p!=' ')p++;
	while(*p==' ')p++;
	return p;
}


static char my_strcmp(const char *s, const char *t)
{
	while (*s == *t) {
		s++;
		t++;
		if (*t == '\0' && (*s <= ' ' || *s == ';'))
			return 1;
	}
	return 0;
}

/* NEW: 处理lock/rep指令的辅助函数 */
static const char *get_prefix(UCHAR *s, int len)
{
	if (len == 4 && s[0]=='l' && s[1]=='o' && s[2]=='c' && s[3]=='k')
		return "LOCK ";
	if (len == 3 && s[0]=='r' && s[1]=='e' && s[2]=='p')
		return "REP ";
	if (len == 4 && s[0]=='r' && s[1]=='e' && s[2]=='p' && s[3]=='e')
		return "REPE ";
	if (len == 4 && s[0]=='r' && s[1]=='e' && s[2]=='p' && s[3]=='z')
		return "REPZ ";
	if (len == 5 && s[0]=='r' && s[1]=='e' && s[2]=='p' && s[3]=='n' && s[4]=='e')
		return "REPNE ";
	if (len == 5 && s[0]=='r' && s[1]=='e' && s[2]=='p' && s[3]=='n' && s[4]=='z')
		return "REPNZ ";
	return NULL;
}

/* NEW: 处理段超越前缀的辅助函数*/
static int is_seg_prefix(UCHAR *p){
	return p[0] == '%' && p[3] == ':' && p[2] == 's'
	    && (p[1] == 'c' || p[1] == 'd' || p[1] == 'e'
	     || p[1] == 'f' || p[1] == 'g' || p[1] == 's');
}

/*NEW: -i选项下，C库函数的内联展开*/
static void inline_strlen(void){
	int id = inline_counter++;
	outputf("\tMOV ECX,[ESP]" NL);
	outputf(".Lstrlen_%d_align:" NL, id);
	outputf("\tTEST ECX,3" NL);
	outputf("\tJZ .Lstrlen_%d_loop" NL, id);
	outputf("\tCMP BYTE [ECX],0" NL);
	outputf("\tJE .Lstrlen_%d_found" NL, id);
	outputf("\tINC ECX" NL);
	outputf("\tJMP .Lstrlen_%d_align" NL, id);
	outputf(".Lstrlen_%d_loop:" NL, id);
	outputf("\tMOV EDX,[ECX]" NL);
	outputf("\tMOV EAX,EDX" NL);
	outputf("\tSUB EAX,0x01010101" NL);
	outputf("\tNOT EDX" NL);
	outputf("\tAND EAX,EDX" NL);
	outputf("\tAND EAX,0x80808080" NL);
	outputf("\tJNZ .Lstrlen_%d_found4" NL, id);
	outputf("\tADD ECX,4" NL);
	outputf("\tJMP .Lstrlen_%d_loop" NL, id);
	outputf(".Lstrlen_%d_found4:" NL, id);
	outputf("\tBSF EAX,EAX" NL);
	outputf("\tSHR EAX,3" NL);
	outputf("\tADD ECX,EAX" NL);
	outputf(".Lstrlen_%d_found:" NL, id);
	outputf("\tMOV EAX,ECX" NL);
	outputf("\tSUB EAX,[ESP]" NL);
}
static void inline_strcpy(void){
	int id = inline_counter++;
	outputf("\tMOV EDX,[ESP]" NL);
	outputf("\tMOV ECX,[ESP+4]" NL);
	outputf(".Lstrcpy_%d_loop:" NL, id);
	outputf("\tMOV AL,[ECX]" NL);
	outputf("\tMOV [EDX],AL" NL);
	outputf("\tINC ECX" NL);
	outputf("\tINC EDX" NL);
	outputf("\tTEST AL,AL" NL);
	outputf("\tJNZ .Lstrcpy_%d_loop" NL, id);
	outputf("\tMOV EAX,[ESP]" NL);
}
static void inline_strcat(void){
	int id = inline_counter++;
	outputf("\tMOV EDX,[ESP]" NL);
	outputf("\tMOV ECX,[ESP+4]" NL);
	outputf(".Lstrcat_%d_find:" NL, id);
	outputf("\tCMP BYTE [EDX],0" NL);
	outputf("\tJE .Lstrcat_%d_append" NL, id);
	outputf("\tINC EDX" NL);
	outputf("\tJMP .Lstrcat_%d_find" NL, id);
	outputf(".Lstrcat_%d_append:" NL, id);
	outputf("\tMOV AL,[ECX]" NL);
	outputf("\tMOV [EDX],AL" NL);
	outputf("\tINC ECX" NL);
	outputf("\tINC EDX" NL);
	outputf("\tTEST AL,AL" NL);
	outputf("\tJNZ .Lstrcat_%d_append" NL, id);
	outputf("\tMOV EAX,[ESP]" NL);
}
static void inline_strcmp(void){
	int id = inline_counter++;
	outputf("\tMOV EDX,[ESP]" NL);
	outputf("\tMOV ECX,[ESP+4]" NL);
	outputf(".Lstrcmp_%d_loop:" NL, id);
	outputf("\tMOV AL,[EDX]" NL);
	outputf("\tMOV AH,[ECX]" NL);
	outputf("\tCMP AL,AH" NL);
	outputf("\tJNE .Lstrcmp_%d_diff" NL, id);
	outputf("\tTEST AL,AL" NL);
	outputf("\tJE .Lstrcmp_%d_eq" NL, id);
	outputf("\tINC EDX" NL);
	outputf("\tINC ECX" NL);
	outputf("\tJMP .Lstrcmp_%d_loop" NL, id);
	outputf(".Lstrcmp_%d_diff:" NL, id);
	outputf("\tMOVZX EDX,AH" NL);
	outputf("\tMOVZX EAX,AL" NL);
	outputf("\tSUB EAX,EDX" NL);
	outputf("\tJMP .Lstrcmp_%d_done" NL, id);
	outputf(".Lstrcmp_%d_eq:" NL, id);
	outputf("\tXOR EAX,EAX" NL);
	outputf(".Lstrcmp_%d_done:" NL, id);
}
static void inline_memcpy(void){
	int id = inline_counter++;
	outputf("\tMOV EAX,[ESP]" NL);
	outputf("\tMOV ECX,[ESP+4]" NL);
	outputf("\tMOV EDX,[ESP+8]" NL);
	outputf("\tTEST EDX,EDX" NL);
	outputf("\tJZ .Lmemcpy_%d_done" NL, id);
	outputf("\tPUSH ESI" NL);
	outputf("\tPUSH EDI" NL);
	outputf("\tMOV EDI,EAX" NL);
	outputf("\tMOV ESI,ECX" NL);
	outputf("\tMOV ECX,EDX" NL);
	outputf("\tSHR ECX,2" NL);
	outputf("\tREP MOVSD" NL);
	outputf("\tMOV ECX,EDX" NL);
	outputf("\tAND ECX,3" NL);
	outputf("\tREP MOVSB" NL);
	outputf("\tPOP EDI" NL);
	outputf("\tPOP ESI" NL);
	outputf(".Lmemcpy_%d_done:" NL, id);
	outputf("\tMOV EAX,[ESP]" NL);
}
static void inline_memset(void){
	int id = inline_counter++;
	outputf("\tMOV EDX,[ESP]" NL);
	outputf("\tMOV ECX,[ESP+8]" NL);
	outputf("\tMOVZX EAX,BYTE [ESP+4]" NL);
	outputf("\tPUSH EDI" NL);
	outputf("\tMOV EDI,EDX" NL);
	outputf("\tREP STOSB" NL);
	outputf("\tPOP EDI" NL);
	outputf("\tMOV EAX,[ESP]" NL);
}
static void inline_memmove(void){
	int id = inline_counter++;
	outputf("\tPUSH ESI" NL);
	outputf("\tPUSH EDI" NL);
	outputf("\tMOV EAX,[ESP+8]" NL);
	outputf("\tMOV ECX,[ESP+12]" NL);
	outputf("\tMOV EDX,[ESP+16]" NL);
	outputf("\tTEST EDX,EDX" NL);
	outputf("\tJZ .Lmemmove_%d_done" NL, id);
	outputf("\tCMP EAX,ECX" NL);
	outputf("\tJBE .Lmemmove_%d_fwd" NL, id);
	outputf("\tMOV ESI,ECX" NL);
	outputf("\tADD ESI,EDX" NL);
	outputf("\tCMP EAX,ESI" NL);
	outputf("\tJAE .Lmemmove_%d_fwd" NL, id);
	outputf("\tLEA ESI,[ECX+EDX-1]" NL);
	outputf("\tLEA EDI,[EAX+EDX-1]" NL);
	outputf("\tMOV ECX,EDX" NL);
	outputf("\tSTD" NL);
	outputf("\tREP MOVSB" NL);
	outputf("\tCLD" NL);
	outputf("\tJMP .Lmemmove_%d_done" NL, id);
	outputf(".Lmemmove_%d_fwd:" NL, id);
	outputf("\tMOV ESI,ECX" NL);
	outputf("\tMOV EDI,EAX" NL);
	outputf("\tMOV ECX,EDX" NL);
	outputf("\tSHR ECX,2" NL);
	outputf("\tREP MOVSD" NL);
	outputf("\tMOV ECX,EDX" NL);
	outputf("\tAND ECX,3" NL);
	outputf("\tREP MOVSB" NL);
	outputf(".Lmemmove_%d_done:" NL, id);
	outputf("\tPOP EDI" NL);
	outputf("\tPOP ESI" NL);
	outputf("\tMOV EAX,[ESP]" NL);
}
static void inline_memcmp(void){
	int id = inline_counter++;
	outputf("\tPUSH EBX" NL);
	outputf("\tMOV EDX,[ESP+4]" NL);
	outputf("\tMOV ECX,[ESP+8]" NL);
	outputf("\tMOV EBX,[ESP+12]" NL);
	outputf("\tTEST EBX,EBX" NL);
	outputf("\tJZ .Lmemcmp_%d_eq" NL, id);
	outputf(".Lmemcmp_%d_loop:" NL, id);
	outputf("\tMOV AL,[EDX]" NL);
	outputf("\tMOV AH,[ECX]" NL);
	outputf("\tCMP AL,AH" NL);
	outputf("\tJNE .Lmemcmp_%d_diff" NL, id);
	outputf("\tINC EDX" NL);
	outputf("\tINC ECX" NL);
	outputf("\tDEC EBX" NL);
	outputf("\tJNZ .Lmemcmp_%d_loop" NL, id);
	outputf(".Lmemcmp_%d_eq:" NL, id);
	outputf("\tXOR EAX,EAX" NL);
	outputf("\tPOP EBX" NL);
	outputf("\tJMP .Lmemcmp_%d_done" NL, id);
	outputf(".Lmemcmp_%d_diff:" NL, id);
	outputf("\tMOVZX EDX,AL" NL);
	outputf("\tMOVZX ECX,AH" NL);
	outputf("\tMOV EAX,EDX" NL);
	outputf("\tSUB EAX,ECX" NL);
	outputf("\tPOP EBX" NL);
	outputf(".Lmemcmp_%d_done:" NL, id);
}
static void inline_udivdi3_sub(char flag){
	int id = inline_counter++;
	outputf("\tPUSH EBX" NL);
	outputf("\tPUSH ESI" NL);
	outputf("\tPUSH EDI" NL);
	outputf("\tPUSH EBP" NL);
	outputf("\tMOV ESI,[ESP+16]" NL);
	outputf("\tMOV EDI,[ESP+20]" NL);
	outputf("\tXOR EAX,EAX" NL);     
	outputf("\tXOR EDX,EDX" NL);     
	outputf("\tXOR EBX,EBX" NL);     
	outputf("\tXOR ECX,ECX" NL);     
	outputf("\tMOV EBP,64" NL);
	outputf(".Ldivdi3_%d_loop:" NL, id);
	outputf("\tSHL EBX,1" NL);
	outputf("\tRCL ECX,1" NL);
	outputf("\tSHL ESI,1" NL);
	outputf("\tRCL EDI,1" NL);
	outputf("\tADC EBX,0" NL);
	outputf("\tSHL EAX,1" NL);
	outputf("\tRCL EDX,1" NL);
	outputf("\tCMP ECX,[ESP+28]" NL);
	outputf("\tJB .Ldivdi3_%d_nosub" NL, id);
	outputf("\tJA .Ldivdi3_%d_dosub" NL, id);
	outputf("\tCMP EBX,[ESP+24]" NL);
	outputf("\tJB .Ldivdi3_%d_nosub" NL, id);
	outputf(".Ldivdi3_%d_dosub:" NL, id);
	outputf("\tSUB EBX,[ESP+24]" NL);
	outputf("\tSBB ECX,[ESP+28]" NL);
	outputf("\tOR EAX,1" NL);
	outputf("\tJMP .Ldivdi3_%d_next" NL, id);
	outputf(".Ldivdi3_%d_nosub:" NL, id);
	outputf(".Ldivdi3_%d_next:" NL, id);
	outputf("\tDEC EBP" NL);
	outputf("\tJNZ .Ldivdi3_%d_loop" NL, id);
	if (flag) {
		outputf("\tMOV EAX,EBX" NL);
		outputf("\tMOV EDX,ECX" NL);
	}
	outputf("\tPOP EBP" NL);
	outputf("\tPOP EDI" NL);
	outputf("\tPOP ESI" NL);
	outputf("\tPOP EBX" NL);
}

static void inline_udivdi3(void){
	inline_udivdi3_sub(0);
}

static void inline_umoddi3(void){
	inline_udivdi3_sub(1);
}



static UCHAR *convmain(UCHAR *src0, UCHAR *src1, UCHAR *dest0, UCHAR *dest1, struct STR_FLAGS flags)
{
	UCHAR *p, *q, *r, *s, *t;
	UCHAR intext = 0, c, flag, flag1, flag2;
	// 指令表
	static UCHAR no_params[][32] = {
		"cld     CLD",
		"cltd    CDQ",
		"cmpsb   CMPSB",
		"cwtd    CWD",
		"cwtl    CWDE",
		"cbtw    CBW",
		"fabs    FABS",
		"fchs    FCHS",
		"fcos    FCOS",
		"fld1    FLD1",
		"fldz    FLDZ",
		"fsin    FSIN",
		"fsqrt   FSQRT",
		"fucom   FUCOM",
		"fucomp  FUCOMP",
		"fucompp FUCOMPP",
		"leave   LEAVE",
		"movsb   MOVSB",
		"movsl   MOVSD",
		"rep     REP",
		"repe    REPE",
		"repne   REPNE",
		"ret     RET",
		"sahf    SAHF",
		"scasb   SCASB",
		"stosb   STOSB",
		"stosl   STOSD",
		"nop     NOP",
		"lahf    LAHF",  
		"xlat    XLAT",
		"xlatb   XLATB",
		"lodsb   LODSB",
		"lodsl   LODSD",
		"scasl   SCASD",
		"cmpsl   CMPSD",
		"movsw   MOVSW",
		"stosw   STOSW",
		"scasw   SCASW",
		"cmpsw   CMPSW",
		"lodsw   LODSW",
		"cltq    CDQE",
		"cqto    CQO",
		"cmpsq   CMPSQ",
		"movsq   MOVSQ",
		"stosq   STOSQ",
		"lodsq   LODSQ",
		"scasq   SCASQ",
		"pushfq  PUSHFQ",
		"popfq   POPFQ",
		"retq    RET",
		"\0"
	};
	
	static UCHAR one_param[][32] = {
		"0call    CALL",
		"1decb    DEC",
		"4decl    DEC",
		"2decw    DEC",
		"1divb    DIV",
		"4divl    DIV",
		"2divw    DIV",
		"8faddl   FADD",
		"4fadds   FADD",
		"8fdivl   FDIV",
		"4fdivs   FDIV",
		"8fdivrl  FDIVR",
		"4fdivrs  FDIVR",
		"4fidivl  FIDIV",
		"4fidivrl FIDIVR",
		"2filds   FILD",
		"4fildl   FILD",
		"8fildq   FILD",
		"4fimull  FIMUL",
		"2fistps  FISTP",
		"4fistpl  FISTP",
		"8fistpq  FISTP",
		"2fists   FIST",
		"4fistl   FIST",
		"3fld     FLD",
		"2fldcw   FLDCW",
		"8fldl    FLD",
		"4flds    FLD",
		"8fmull   FMUL",
		"4fmuls   FMUL",
		"2fnstcw  FNSTCW",
		"2fnstsw  FNSTSW",
		"8fstl    FST",
		"3fstp    FSTP",
		"8fstpl   FSTP",
		"4fstps   FSTP",
		"4fsts    FST",
		"8fsubl   FSUB",
		"8fsubrl  FSUBR",
		"4fsubrs  FSUBR",
		"3fucom   FUCOM",
		"3fucomp  FUCOMP",
		"3fxch    FXCH",
		"1idivb   IDIV",
		"4idivl   IDIV",
		"2idivw   IDIV",
		"1imulb   IMUL",
		"4imull   IMUL",
		"2imulw   IMUL",
		"1incb    INC",
		"4incl    INC",
		"2incw    INC",
		"0ja      JA",
		"0jae     JAE",
		"0jb      JB",
		"0jbe     JBE",
		"0je      JE",
		"0jg      JG",
		"0jge     JGE",
		"0jl      JL",
		"0jle     JLE",
		"0jmp     JMP",
		"0jne     JNE",
		"0jnp     JNP",
		"0jns     JNS",
		"0jp      JP",
		"0js      JS",
		"0jo      JO",
		"0jno     JNO",
		"0jc      JB",
		"0jnc     JAE",
		"0jz      JE",
		"0jnz     JNE",
		"0jna     JBE",
		"0jnae    JB",
		"0jnb     JAE",
		"0jnbe    JA",
		"0jpe     JP",
		"0jpo     JNP",
		"0jng     JLE",
		"0jnge    JL",
		"0jnl     JGE",
		"0jnle    JG",
		"0jecxz   JECXZ",
		"0loop    LOOP",
		"1mulb    MUL",
		"4mull    MUL",
		"2mulw    MUL",
		"1negb    NEG",
		"4negl    NEG",
		"2negw    NEG",
		"1notb    NOT",
		"4notl    NOT",
		"2notw    NOT",
		"4popl    POP",
		"4pushl   PUSH",
		"4ret     RET",
		"1seta    SETA",
		"1setae   SETAE",
		"1setb    SETB",
		"1setbe   SETBE",
		"1sete    SETE",
		"1setg    SETG",
		"1setge   SETGE",
		"1setl    SETL",
		"1setle   SETLE",
		"1setne   SETNE",
		"1setnp   SETNP",
		"1setns   SETNS",
		"1sets    SETS",
		"1setp    SETP",
		"1seto    SETO",
		"1setno   SETNO",
		"1setc    SETB",
		"1setnc   SETAE",
		"1setz    SETE",
		"1setnz   SETNE",
		"1setna   SETBE",
		"1setnae  SETB",
		"1setnb   SETAE",
		"1setnbe  SETA",
		"1setpe   SETP",
		"1setpo   SETNP",
		"1setng   SETLE",
		"1setnge  SETL",
		"1setnl   SETGE",
		"1setnle  SETG",
		"4bswap  BSWAP",
		"4bswapl BSWAP",
		"2pushw  PUSH",
		"2popw   POP",
		"0loope  LOOPE",
		"0loopz  LOOPE",
		"0loopne LOOPNE",
		"0loopnz LOOPNE",
		"0jcxz   JCXZ",
		"8cmpxchg8b CMPXCHG8B",
		"8decq    DEC",
		"8divq    DIV",
		"8idivq   IDIV",
		"8imulq   IMUL",
		"8incq    INC",
		"8mulq    MUL",
		"8negq    NEG",
		"8notq    NOT",
		"8popq    POP",
		"8pushq   PUSH",
		"8bswapq  BSWAP",
		"0jrcxz   JRCXZ",
		"\0"
	};
	
	static UCHAR one_shifts[][32] = {
		"1salb    SAL",
		"4sall    SAL",
		"2salw    SAL",
		"1sarb    SAR",
		"4sarl    SAR",
		"2sarw    SAR",
		"1shrb    SHR",
		"4shrl    SHR",
		"2shrw    SHR",
		"8salq    SAL",
		"8sarq    SAR",
		"8shrq    SHR",
		"\0"
	};
	
	static UCHAR two_params[][32] = {
		"1addb    ADD",
		"4addl    ADD",
		"2addw    ADD",
		"1andb    AND",
		"4andl    AND",
		"2andw    AND",
		"1cmpb    CMP",
		"4cmpl    CMP",
		"2cmpw    CMP",
		"3fadd    FADD",
		"3faddp   FADDP",
		"3fdivp   FDIVRP",
		"3fdivrp  FDIVP",
		"3fmul    FMUL",
		"3fmulp   FMULP",
		"3fsubp   FSUBRP",
		"3fsubrp  FSUBP",
		"4imull   IMUL",
		"2imulw   IMUL",
		"1inb     IN",
		"4inl     IN",
		"2inw     IN",
		"4leal    LEA",
		"1movb    MOV",
		"4movl    MOV",
		"2movw    MOV",
		"1movsbl  MOVSX",
		"1movsbw  MOVSX",
		"2movswl  MOVSX",
		"1movzbl  MOVZX",
		"1movzbw  MOVZX",
		"2movzwl  MOVZX",
		"1orb     OR",
		"4orl     OR",
		"2orw     OR",
		"1outb    OUT",
		"4outl    OUT",
		"2outw    OUT",
		"1rolb    ROL",
		"4roll    ROL",
		"2rolw    ROL",
		"1salb    SAL",
		"4sall    SAL",
		"2salw    SAL",
		"1sarb    SAR",
		"4sarl    SAR",
		"2sarw    SAR",
		"4sbbl    SBB",
		"1shrb    SHR",
		"4shrl    SHR",
		"2shrw    SHR",
		"1subb    SUB",
		"4subl    SUB",
		"2subw    SUB",
		"1testb   TEST",
		"4testl   TEST",
		"2testw   TEST",
		"1xchgb   XCHG",
		"4xchgl   XCHG",
		"2xchgw   XCHG",
		"1xorb    XOR",
		"4xorl    XOR",
		"2xorw    XOR",
		"2btw    BT",
		"4btl    BT",
		"2btsw   BTS",
		"4btsl   BTS",
		"2btrw   BTR",
		"4btrl   BTR",
		"2btcw   BTC",
		"4btcl   BTC",
		"1sbbb    SBB",
		"2sbbw    SBB",
		"1shlb    SHL",
		"4shll    SHL",
		"2shlw    SHL",	
		"1adcb    ADC",
		"4adcl    ADC",
		"2adcw    ADC",
		"1rorb    ROR",
		"4rorl    ROR",
		"2rorw    ROR",
		"1xaddb   XADD",
		"2xaddw   XADD",
		"4xaddl   XADD",
		"1cmpxchgb CMPXCHG",
		"4cmpxchgl CMPXCHG",
		"2cmpxchgw CMPXCHG",
		"3movaps  MOVAPS",
		"3movups  MOVUPS",
		"3movdqa  MOVDQA",
		"3movdqu  MOVDQU",
		"4cmovol  CMOVO",
		"4cmovnol CMOVNO",
		"4cmovbl  CMOVB",
		"4cmovael CMOVAE",
		"4cmovel  CMOVE",
		"4cmovnel CMOVNE",
		"4cmovbel CMOVBE",
		"4cmoval  CMOVA",
		"4cmovsl  CMOVS",
		"4cmovnsl CMOVNS",
		"4cmovpl  CMOVP",
		"4cmovnpl CMOVNP",
		"4cmovll  CMOVL",
		"4cmovgel CMOVGE",
		"4cmovlel CMOVLE",
		"4cmovgl  CMOVG",	
		"4cmovcl  CMOVB",
		"4cmovncl CMOVAE",
		"4cmovzl  CMOVE",
		"4cmovnzl CMOVNE",
		"4cmovnal CMOVBE",
		"4cmovnael CMOVB",
		"4cmovnbl  CMOVAE",
		"4cmovnbel CMOVA",
		"4cmovpel  CMOVP",
		"4cmovpol  CMOVNP",
		"4cmovngel CMOVL",
		"4cmovnll  CMOVGE",
		"4cmovngl  CMOVLE",
		"4cmovnlel CMOVG",
		"8addq    ADD",
		"8adcq    ADC",
		"8andq    AND",
		"8cmpq    CMP",
		"8movq    MOV",
		"8orq     OR",
		"8sbbq    SBB",
		"8shlq    SHL",
		"8shrq    SHR",
		"8sarq    SAR",
		"8salq    SAL",
		"8subq    SUB",
		"8testq   TEST",
		"8xchgq   XCHG",
		"8xorq    XOR",
		"8leaq    LEA",
		"8imulq   IMUL",
		"8rolq    ROL",
		"8rorq    ROR",
		"8btq     BT",
		"8btsq    BTS",
		"8btrq    BTR",
		"8btcq    BTC",
		"8xaddq   XADD",
		"8cmpxchgq CMPXCHG",
		"1movsbq  MOVSX",
		"2movswq  MOVSX",
		"4movslq  MOVSXD",
		"1movzbq  MOVZX",
		"2movzwq  MOVZX",
		"8movabsq MOV",
		"8cmovoq   CMOVO",
		"8cmovnoq  CMOVNO",
		"8cmovbq   CMOVB",
		"8cmovaeq  CMOVAE",
		"8cmoveq   CMOVE",
		"8cmovneq  CMOVNE",
		"8cmovbeq  CMOVBE",
		"8cmovaq   CMOVA",
		"8cmovsq   CMOVS",
		"8cmovnsq  CMOVNS",
		"8cmovpq   CMOVP",
		"8cmovnpq  CMOVNP",
		"8cmovlq   CMOVL",
		"8cmovgeq  CMOVGE",
		"8cmovleq  CMOVLE",
		"8cmovgq   CMOVG",
		"8cmovcq   CMOVB",
		"8cmovncq  CMOVAE",
		"8cmovzq   CMOVE",
		"8cmovnzq  CMOVNE",
		"8cmovnaq  CMOVBE",
		"8cmovnaeq CMOVB",
		"8cmovnbq  CMOVAE",
		"8cmovnbeq CMOVA",
		"8cmovpeq  CMOVP",
		"8cmovpoq  CMOVNP",
		"8cmovngeq CMOVL",
		"8cmovnlq  CMOVGE",
		"8cmovngq  CMOVLE",
		"8cmovnleq CMOVG",
		"3cmovo    CMOVO",
		"3cmovno   CMOVNO",
		"3cmovb    CMOVB",
		"3cmovae   CMOVAE",
		"3cmove    CMOVE",
		"3cmovne   CMOVNE",
		"3cmovbe   CMOVBE",
		"3cmova    CMOVA",
		"3cmovs    CMOVS",
		"3cmovns   CMOVNS",
		"3cmovp    CMOVP",
		"3cmovnp   CMOVNP",
		"3cmovl    CMOVL",
		"3cmovge   CMOVGE",
		"3cmovle   CMOVLE",
		"3cmovg    CMOVG",
		"3cmovc    CMOVB",
		"3cmovnc   CMOVAE",
		"3cmovz    CMOVE",
		"3cmovnz   CMOVNE",
		"3cmovna   CMOVBE",
		"3cmovnae  CMOVB",
		"3cmovnb   CMOVAE",
		"3cmovnbe  CMOVA",
		"3cmovpe   CMOVP",
		"3cmovpo   CMOVNP",
		"3cmovnge  CMOVL",
		"3cmovnl   CMOVGE",
		"3cmovng   CMOVLE",
		"3cmovnle  CMOVG",
		"\0"
	};
	static UCHAR three_params[][32] = {
		"4imull   IMUL",
		"2imulw   IMUL",
		"2shldw   SHLD",
		"4shldl   SHLD",
		"2shrdw   SHRD",
		"4shrdl   SHRD",
		"8imulq   IMUL",
		"8shldq   SHLD",
		"8shrdq   SHRD",
		"\0"
	};
	static UCHAR fdivfsub[][32] = {
		"1fdiv    FDIV",
		"0fdivr   FDIV",
		"1fsub    FSUB",
		"0fsubr   FSUB",
		"\0"
	};

	int i, j;
	int currentsection=SECTION_TEXT; 

	dest0_ = dest0;
	dest1_ = dest1;

	//位数输出 
	if(flags.opt[FLAG_m]==32){
		outputf("[BITS 32]" NL);
	}
	else{
		outputf("[BITS 64]" NL);
	}

	//段属性对齐（原gas2nask） 
	if (flags.opt[FLAG_T]) {
		output(21, "[SECTION .text align=");
		output(flags.opt[FLAG_T], param_p[FLAG_T]);
		output(1 + LEN_NL, "]" NL);
	}
	if (flags.opt[FLAG_D]) {
		output(21, "[SECTION .data align=");
		output(flags.opt[FLAG_D], param_p[FLAG_D]);
		output(1 + LEN_NL, "]" NL);
	}
	if (flags.opt[FLAG_B]) {
		output(20, "[SECTION .bss align=");
		output(flags.opt[FLAG_B], param_p[FLAG_B]);
		output(1 + LEN_NL, "]" NL);
	}

	if (flags.opt[FLAG_t]) {
		output(15 + LEN_NL + 7, "[SECTION .text]" NL "\tALIGN\t");
		output(flags.opt[FLAG_t], param_p[FLAG_t]);
		output(LEN_NL, NL);
	}
	if (flags.opt[FLAG_d]) {
		output(16 + LEN_NL + 7, "[SECTION .data]" NL "\tALIGNB\t");
		output(flags.opt[FLAG_d], param_p[FLAG_d]);
		output(LEN_NL, NL);
	}
	if (flags.opt[FLAG_b]) {
		output(15 + LEN_NL + 7, "[SECTION .bss]" NL "\tALIGNB\t");
		output(flags.opt[FLAG_b], param_p[FLAG_b]);
		output(LEN_NL, NL);
	}

	/* EXTERN提取 */
	if (src0 > &src1[-1])
		goto no_src;
	if (src1[-1] != '\n') {
		errflag = 1;
		goto no_src;
	}
	

	/*64位处理模式天然兼容32位*/
	UCHAR prefix;
	/*避免lock/rep之后的指令名被当作外部符号名，要特殊处理*/
	r = src0;
	p = dest0_ + (dest1 - dest0_) / 2;
	q = p;
	flag2 = 1;
	do {
		r = skipspace(r);
		if (r >= src1) break;
		s = seek_token_end(r);
		prefix = 0;
		if (r[0] == '.') {
			if (r[1] == 't' && r[2] == 'e' && r[3] == 'x' && r[4] == 't' && r[5] <= ' ') {
				flag2 = 1;
				goto ext_skip2;
			}
			if (r[1] == 'd' && r[2] == 'a' && r[3] == 't' && r[4] == 'a' && r[5] <= ' ') {
				flag2 = 1;
				goto ext_skip2;
			}
			if (r[1] == 'b' && r[2] == 's' && r[3] == 's' && r[4] <= ' ') {
				flag2 = 1;
				goto ext_skip2;
			}
			if (r[1] == 's' && r[2] == 'e' && r[3] == 'c' && r[4] == 't' && r[5] == 'i' && r[6] == 'o' && r[7] == 'n' && r[8] <= ' ') {
				flag2 = 1;
				goto ext_skip2;
			}
			if ((r[1]=='c' && r[2]=='o' && r[3]=='m' && r[4]=='m' && r[5] <= ' ') ||
			    (r[1]=='l' && r[2]=='c' && r[3]=='o' && r[4]=='m' && r[5]=='m' && r[6] <= ' ')) {
				UCHAR *sym;
				int symlen;
				if (r[1] == 'c')
					sym = skipspace(r + 5);
				else
					sym = skipspace(r + 6);
				if (is_sym_start(*sym)) {
					UCHAR *ss = sym;
					while (*ss != ':' && *ss != '+' && *ss > ' ' && *ss != '(' &&
					       *ss != '#' && *ss != '*' && *ss != '$' && *ss != ')' &&
					       *ss != 0x22 && *ss != ',' && *ss != ';' && *ss != '-')
						ss++;
					symlen = (int)(ss - sym);
					if (symlen > 0 && symlen <= 255) {
						if (q > p) {
							t = p;
							do {
								t += 2;
								if (t[-2] != symlen) {
			ext_next_common:
									t += t[-2];
									continue;
								}
								for (i = symlen - 1; i >= 0; i--) {
									if (sym[i] != t[i])
										goto ext_next_common;
								}
								t[-1] = 0x01;
								goto ext_skip2;
							} while (t < q);
						}
						if (q + symlen + 2 > dest1)
							goto err;
						q[0] = (UCHAR)symlen;
						q[1] = 0x01;
						q += 2;
						for (i = 0; i < symlen; i++)
							*q++ = sym[i];
					}
				}
				goto ext_skip2;
			}
			goto ext_skip2;
		}
		if (r[0] == '#') goto ext_skip2;
		if (r[0] == '/') goto ext_skip2;
		if (flag2 == 0) goto ext_skip2;

		if (s - r != 0 && *s == ':' && is_sym_start(*r)) {
			if (s - r > 255) goto ext_skip0;
			c = (UCHAR)(s - r);
			if (q > p) {
				t = p;
				do {
					t += 2;
					if (t[-2] != c) {
	ext_next_label2:
						t += t[-2];
						continue;
					}
					for (i = c - 1; i >= 0; i--) {
						if (r[i] != t[i])
							goto ext_next_label2;
					}
					t[-1] = 0x01;
					goto ext_skip0;
				} while (t < q);
			}
			if (q + c + 2 > dest1)
				goto err;
			q[0] = c;
			q[1] = 0x01;
			q += 2;
			for (i = 0; i < c; i++)
				*q++ = r[i];
			goto ext_skip0;
		}

		if(get_prefix(r, (int)(s-r))) prefix = 1;

ext_skip0:
		for (;;) {
			if (*s == 0x22) {
				do {
					s++;
					if (*s == '\\' && s[1] == 0x22)
						s += 2;
					if (*s == '\n')
						break;
				} while (*s != 0x22);
			}
			if (*s == ';') break;
			if (*s == '#') break;
			if (*s == '\r') break;
			if (*s == '\n') break;
			r = skipspace(s + 1);
			s = seek_token_end(r);
			if (prefix) {
				prefix = 0;
				goto ext_skip1;
			}
			if (is_sym_start(*r)) {
				if (s - r > 255) goto ext_skip1;
				c = (UCHAR)(s - r);
				if (q > p) {
					t = p;
					do {
						t += 2;
						if (t[-2] != c) {
		ext_next_label:
							t += t[-2];
							continue;
						}
						for (i = c - 1; i >= 0; i--) {
							if (r[i] != t[i])
								goto ext_next_label;
						}
						goto ext_skip1;
					} while (t < q);
				}
				if (q + c + 2 > dest1)
					goto err;
				q[0] = c;
				q[1] = 0x00;
				q += 2;
				for (i = 0; i < c; i++)
					*q++ = r[i];
			}
ext_skip1:
			;
		}
ext_skip2:
		while (*s != '\n') s++;
		r = s + 1;
	} while (r < src1);

	if (q > p) {
		do {
			p += 2;
			if (p[-1] == 0x00) {
				if (dest0_ + 8 + p[-2] + LEN_NL > p)
					goto err;
				if (flags.opt[FLAG_no_extern] == 1)
					goto skip_extern;
				outputf("\tEXTERN\t%.*s" NL, p[-2], (char*)p);
			}
skip_extern:
			p += p[-2];
		} while (p < q);
	}
	 


	/* 一般变换 */
	flag2 = 1;
	
	do {
		/* 可以假定行尾总是有 '\n' */
		src0 = skipspace(src0);

		/* 伪指令 */
		if (*src0 == '.') {
			if (src0[1] == 'f' && src0[2] == 'i' && src0[3] == 'l' && src0[4] == 'e' && src0[5] <= ' ') {
				/* .file */
				//update：跳过，因标准nasm没有[FILE] 
				goto skip;
				//这里之后的部分不会被.file分支执行，只保留其err_skip和skip的语义 
				src0 = skipspace(src0 + 5);
				if (*src0 != 0x22) {
	err_skip:
					msgout("skip:");
					p = src0;
					while (*p++ != '\n');
					msgout0(p - src0, src0);
					errflag = 1;
					src0 = p;
					continue;
				}
				p = src0;
				do {
					p++;
				} while (*p != 0x22 && *p != '\n');
				output(6, "[FILE ");
				output(p - src0, src0);
				src0 = p;
				output(2 + LEN_NL, "\"]" NL);
	skip:
				while (*src0 != '\n')
					src0++;
				src0++;
				continue;
			}
			if (src0[1] == 's' && src0[2] == 'e' && src0[3] == 'h' && src0[4] == '_') {
				goto skip;
			}
			if (src0[1] == 't' && src0[2] == 'e' && src0[3] == 'x' && src0[4] == 't' && src0[5] <= ' ') {
				/* .text */
				intext = 1;
				flag2 = 1;
				currentsection=SECTION_TEXT;
				output(15 + LEN_NL, "[SECTION .text]" NL);
				goto skip;
			}
			if (src0[1] == 'd' && src0[2] == 'a' && src0[3] == 't' && src0[4] == 'a' && src0[5] <= ' ') {
				/* .data */
				intext = 0;
				flag2 = 1;
				currentsection=SECTION_DATA;
				output(15 + LEN_NL, "[SECTION .data]" NL);
				goto skip;
			}
			if (src0[1] == 'b' && src0[2] == 's' && src0[3] == 's' && src0[4] <= ' ') {
				/* .bss */
				intext = 0;
				flag2 = 1;
				currentsection=SECTION_BSS;
				output(14 + LEN_NL, "[SECTION .bss]" NL);
				goto skip;
			}
			if (src0[1]=='r' && src0[2]=='d' && src0[3]=='a' && src0[4]=='t' && src0[5]=='a' && src0[6] <= ' ') {		//这里！ 
				/* .rdata */
		        intext = 0;
				flag2 = 1;
				currentsection=SECTION_RDATA;
		        output(16 + LEN_NL, "[SECTION .rdata]" NL);
		        goto skip;
		    }
			if (src0[1] == 'g' && src0[2] == 'l' && src0[3] == 'o' && src0[4] == 'b' && src0[5] == 'l' && src0[6] <= ' ') {
				/* .globl */
				src0 += 6;
				output(8, "\tGLOBAL\t");
				for (;;) {
					src0 = skipspace(src0);
					p = getparam(src0);
					output(p - src0, src0);
					if (*p != ',')
						break;
					output(1, ",");
					src0 = p + 1;
				}
				output(LEN_NL, NL);
				goto skip;
			}
			if (src0[1] == 's' && src0[2] == 'e' && src0[3] == 'c' && src0[4] == 't' && src0[5] == 'i' &&
				src0[6] == 'o' && src0[7] == 'n' && src0[8] <= ' ') {
				/* .section */
				
				src0 = skipspace(src0 + 8);
			    p = getparam(src0);
			
			    /* .text 及 .text.* */
			    if (p - src0 >= 5 && src0[0]=='.' && src0[1]=='t' && src0[2]=='e'
			        && src0[3]=='x' && src0[4]=='t') {
			        intext = 1; flag2 = 1;
			        currentsection=SECTION_TEXT;
			        output(15 + LEN_NL, "[SECTION .text]" NL);
			        goto skip;
			    }
			    /* .data 及 .data.* */
			    if (p - src0 >= 5 && src0[0]=='.' && src0[1]=='d' && src0[2]=='a'
			        && src0[3]=='t' && src0[4]=='a') {
			        intext = 0; flag2 = 1;
			        currentsection=SECTION_DATA;
			        output(15 + LEN_NL, "[SECTION .data]" NL);
			        goto skip;
			    }
			    /* .bss 及 .bss.* */
			    if (p - src0 >= 4 && src0[0]=='.' && src0[1]=='b' && src0[2]=='s'
			        && src0[3]=='s') {
			        intext = 0; flag2 = 1;
			        currentsection=SECTION_BSS;
			        output(14 + LEN_NL, "[SECTION .bss]" NL);
			        goto skip;
			    }
			    /* .rdata 及 .rdata$* / .rdata.* */
			    if (p - src0 >= 6 && src0[0]=='.' && src0[1]=='r' && src0[2]=='d'
			        && src0[3]=='a' && src0[4]=='t' && src0[5]=='a') {
			        intext = 0; flag2 = 1;
			        currentsection=SECTION_RDATA;
			        output(sizeof("[SECTION .rdata]" NL) - 1, "[SECTION .rdata]" NL);
			        goto skip;
			    }
			    flag2 = 1;
				goto skip;
			}
			/* NEW: 支持.comm/.lcomm */
			
			/*新增：.comm*/
			/*这个在使用静态变量的场景常出现*/
			if (src0[1]=='c' && src0[2]=='o' && src0[3]=='m' && src0[4]=='m' && src0[5] <= ' ') {
			    src0 = skipspace(src0 + 5);
			    p = getparam(src0);              /* name */
			    output(8, "\tCOMMON\t");
			    output(p - src0, src0);
			
			    src0 = skipspace(p + 1);         /* 跳过逗号 */
			    p = getparam(src0);              /* size */
			    output(1, " ");
			    output(p - src0, src0);
			
//			    if (*p == ',') {                 /* 第三个对齐参数nasm不支持，忽略*/
//			        src0 = skipspace(p + 1);
//			        p = getparam(src0);
//			        output(1, ":");
//			        output(p - src0, src0);
//			    }
			    output(LEN_NL, NL);
			    goto skip;
			}
			
			/*新增：.lcomm*/
			/*nasm没有类似语法，需要手动用bss段模拟*/
			/* [gas2nasm-mod] .lcomm name, size[, align] -> 切 .bss + name: resb size + 恢复原段 */
			if (src0[1]=='l' && src0[2]=='c' && src0[3]=='o' && src0[4]=='m' && src0[5]=='m' && src0[6] <= ' ') {
			    UCHAR *name_p, *size_p, *align_p = NULL;
			    int name_len, size_len, align_len = 0, savedsection;
			
			    src0 = skipspace(src0 + 6);
			    name_p = src0;  p = getparam(src0);  name_len = p - name_p;
			
			    src0 = skipspace(p + 1);
			    size_p = src0;  p = getparam(src0);  size_len = p - size_p;
			
			    if (*p == ',') {
			        src0 = skipspace(p + 1);
			        align_p = src0;  p = getparam(src0);  align_len = p - align_p;
			    }
			
			    savedsection=currentsection;
			    output(sizeof("[SECTION .bss]" NL)-1, "[SECTION .bss]" NL);
			    /* 对齐：仅当对齐值不是 1 时输出 ALIGNB，避免空操作 */
			    if (align_p != NULL && !(align_len == 1 && *align_p == '1')) {
			        output(8, "\tALIGNB\t");
			        output(align_len, align_p);
			        output(LEN_NL, NL);
			    }
			    output(name_len, name_p);
			    output(2, ":" NL);
			    output(6, "\tRESB\t");
			    output(size_len, size_p);
			    output(LEN_NL, NL);
			    /* 恢复原段 */
			    if (savedsection == SECTION_TEXT)
			        output(sizeof("[SECTION .text]" NL) - 1, "[SECTION .text]" NL);
			    else if (savedsection == SECTION_DATA)
			        output(sizeof("[SECTION .data]" NL) - 1, "[SECTION .data]" NL);
			    else if (savedsection == SECTION_BSS)
			        output(sizeof("[SECTION .bss]" NL) - 1, "[SECTION .bss]" NL);
			    else if (savedsection == SECTION_RDATA)
			        output(sizeof("[SECTION .rdata]" NL) - 1, "[SECTION .rdata]" NL);
			    goto skip;
			}
			
			
			if (src0[1] == 'd' && src0[2] == 'e' && src0[3] == 'f' && src0[4] <= ' ')
				goto skip; /* 跳过 .def */
			if (src0[1] == 'p' && src0[2] == '2' && src0[3] == 'a' && src0[4] == 'l' && src0[5] == 'i' && src0[6] == 'g' &&
					src0[7] == 'n' && src0[8] <= ' ')
				goto skip; /* 跳过 .p2align */
			if (flag2 == 0)
				goto skip;
			if (src0[1] == 'b' && src0[2] == 'a' && src0[3] == 'l' && src0[4] == 'i' && src0[5] == 'g' && src0[6] == 'n'  && src0[7] <= ' ') {
				/* .balign */
				src0 = skipspace(src0 + 7);
				p = getparam(src0);
				if (intext != 0 && flags.opt[FLAG_a] != 0 && (p - src0) == 1 && *src0 == '2')
					goto skip; 
				if (intext)
					output(7, "\tALIGN\t");
				else
					output(8, "\tALIGNB\t");
				output(p - src0, src0);
				src0 = p;
				output(LEN_NL, NL);
				goto skip;
			}
			if (src0[1] == 's' && src0[2] == 'p' && src0[3] == 'a' && src0[4] == 'c' && src0[5] == 'e' && src0[6] <= ' ') {
				/* .space */
				/* UPDATE */
				/* 注：原作者统一用RESB非.bss段实际上不应该用RESB而是用TIMES N DB 0，但实际上因非.bss段是物理上写入文件的，
				nasm规定此时使用RESB等价于用0填充，故原写法理论上正确，只是会被nasm报警告
				修改后的部分，按段区分RESB或TIMES DB 0*/
				src0 = skipspace(src0 + 6);
				p = getparam(src0);
				if(currentsection==SECTION_BSS){
					output(6, "\tRESB\t");
					output(p - src0, src0);
				}else{
					output(7, "\tTIMES\t");
					output(p - src0, src0);
					output(5, "\tDB\t0");	
				}
				src0 = p;
				output(LEN_NL, NL);
				goto skip;
			}
			/*NEW：.zero和.skip的处理，与.space一致。
			.zero/.skip和.space同义，不确定GCC是否会生成，但加上总归更好。 
			从这里开始*/
			if((src0[1] == 'z' && src0[2] == 'e' && src0[3] == 'r' && src0[4] == 'o' && src0[5] <= ' ') ||
			   (src0[1] == 's' && src0[2] == 'k' && src0[3] == 'i' && src0[4] == 'p' && src0[5] <= ' ')){
			   	src0 = skipspace(src0 + 5);
				p = getparam(src0);
				if(currentsection==SECTION_BSS){
					output(6, "\tRESB\t");
					output(p - src0, src0);
				}else{
					output(7, "\tTIMES\t");
					output(p - src0, src0);
					output(5, "\tDB\t0");	
				}
				src0 = p;
				output(LEN_NL, NL);
				goto skip;
			} 
			/*到这里结束*/
			if (src0[1] == 'l' && src0[2] == 'o' && src0[3] == 'n' && src0[4] == 'g' && src0[5] <= ' ') {
				/* .long */
				src0 += 5;
				output(4, "\tDD\t");
	dd_dw_db:
				for (;;) {
					src0 = skipspace(src0);
					p = src0;
					if (*src0 == '\n')
						break;
					do {
						p++;
					} while (*p != ',' && *p != ';' && *p != '\r' && *p != '\n');
					output(p - src0, src0);
					if (*p != ',')
						break;
					output(1, ",");
					src0 = p + 1;
				}
				output(LEN_NL, NL);
				goto skip;
			}
			if (src0[1] == 'b' && src0[2] == 'y' && src0[3] == 't' && src0[4] == 'e' && src0[5] <= ' ') {
				/* .byte */
				src0 += 5;
				output(4, "\tDB\t");
				goto dd_dw_db;
			}
			if (src0[1] == 'w' && src0[2] == 'o' && src0[3] == 'r' && src0[4] == 'd' && src0[5] <= ' ') {
				/* .word */
				src0 += 5;
				output(4, "\tDW\t");
				goto dd_dw_db;
			}
			if (src0[1] == 'q' && src0[2] == 'u' && src0[3] == 'a' && src0[4] == 'd' && src0[5] <= ' ') {
				/* .quad */
				src0 += 5;
				output(4, "\tDQ\t");
				goto dd_dw_db;
			}
			if (src0[1] == 'a' && src0[2] == 's' && src0[3] == 'c' && src0[4] == 'i' && src0[5] == 'i' && src0[6] <= ' ') {
				/* .ascii */
				src0 += 6;
				output(4, "\tDB\t");
				flag1 = 0;
				for (;;) {
					src0 = skipspace(src0);
					p = src0;
					if (*p++ != 0x22)
						break;
					flag = 0;
					for (;;) {
						c = *p++;
						if (c == 0x22)
							break;
						if (c == '\r')
							break; /* 虽是错误，但处理起来麻烦，故忽略 */
						if (c == '\n')
							break; /* 虽是错误，但处理起来麻烦，故忽略 */
						if (c != '\\') {
							if (flag == 0) {
								if (flag1)
									output(1, ",");
								output(1, "\x22");
								flag = 1;
							}
							output(1, &c);
							flag1 = 1;
							continue;
						}
						c = *p++;
						if (c == '\r')
							break; /* 虽是错误，但处理起来麻烦，故忽略 */
						if (c == '\n')
							break; /* 虽是错误，但处理起来麻烦，故忽略 */
						if (flag) {
							output(1, "\x22");
							flag = 0;
						}
						if (flag1)
							output(1, ",");
						if ('0' <= c && c <= '7') {
							c -= '0';
							if ('0' <= *p && *p <= '7')
								c = (c << 3) | (*p++ - '0');
							if ('0' <= *p && *p <= '7')
								c = (c << 3) | (*p++ - '0');
						}
						output(2, "0x");
						output(1, &"0123456789ABCDEF"[(c >> 4) & 0x0f]);
						output(1, &"0123456789ABCDEF"[c & 0x0f]);
						flag1 = 1;
					}
					if (flag) {
						output(1, "\x22");
					//	flag = 0;
					}
					src0 = skipspace(p);
					if (*src0 == '\n')
						break;
					if (*src0 == ';')
						break;
					if (*src0++ != ',')
						break; /* 虽是错误，但处理起来麻烦，故忽略 */
				}
				output(LEN_NL, NL);
				goto skip;
			}
			/* 无匹配项 */
			goto err_skip;
		}

		if (src0[0] == '#')
			goto skip;
		if (src0[0] == '/')
			goto skip;

		/* 通常命令 */
		if (flag2 == 0)
			goto skip;
retry:
		if (*src0 == '\n') {
			src0++;
			output(LEN_NL, NL);
			continue;
		}
		p = src0;
		do {
			p++;
		} while (*p > ' ' && *p != ';');
		if (p[-1] == ':') {
			/* 标签定义 */
			output(p - src0, src0);
			src0 = skipspace(p);
			goto retry;
		}
		output(1, "\t");

		/*NEW : 检测前缀*/
		const char *pfx = get_prefix(src0, p - src0);
		if (pfx != NULL) {
			UCHAR *nxt = skipspace(p);
			if (*nxt != '\n' && *nxt != ';' && *nxt != '\0') {
				int plen = 0;
				while (pfx[plen])
					plen++;
				output(plen, (UCHAR *)pfx);
				src0 = nxt;
				p = src0;
				do {
					p++;
				} while (*p > ' ' && *p != ';');
			}
		}	
		/*到此结束*/
		
		if (p - src0 > 16)
			goto unknown;
			
		/* 无参数指令 */
		for (i = 0; q = &no_params[i][0], *q != '\0'; i++) {
			if (r = opcmp(&q[0], src0)) {
				if (*r == '\n' || *r == ';') { /* 有参数就跳过 */
					output(strlen(tbl_nasm(q)),tbl_nasm(q)); //取消8字符限制 
					output(LEN_NL, NL);
					goto skip;
				}
			}
		}
		//execcmd的内联展开，可能与作者的OSASK操作系统有关但总之标准的gas2nasm用不到 
		if (flags.opt[FLAG_e]) {
			if (r = opcmp("call ", src0)) {
				if (my_strcmp(r, "_lib_execcmd0")) {
					output(41 + LEN_NL * 4,
						"PUSH EBX" NL "LEA EBX,[ESP+4]" NL "CALL 0xc7:0" NL "POP EBX" NL
					);
					goto skip;
				}
				if (my_strcmp(r, "_lib_execcmd1")) {
					output(78 + LEN_NL * 7,
						"POP EAX" NL "PUSH EBX" NL "LEA EBX,[ESP+4]" NL "CALL 0xc7:0" NL
						"POP EBX" NL "PUSH EAX" NL "MOV EAX,[SS:ESP+EAX-8]" NL
					);
					goto skip;
				}
				if (my_strcmp(r, "_lib_execcmd2")) {
					output(76 + LEN_NL * 7,
						"POP EAX" NL "PUSH EBX" NL "LEA EBX,[ESP+4]" NL "CALL 0xc7:0" NL
						"POP EBX" NL "PUSH EAX" NL "MOV EAX,[SS:ESP+EAX]" NL
					);
					goto skip;
				}
			}
		}
		/* NEW: C库函数的内联展开*/
		if(flags.opt[FLAG_i]){
			if(r = opcmp("call ", src0)){
				if(my_strcmp(r, "_strlen")){
					inline_strlen();goto skip;
				}
				if(my_strcmp(r, "_strcpy")){
					inline_strcpy();goto skip;
				}
				if(my_strcmp(r, "_strcat")){
					inline_strcat();goto skip;
				}
				if(my_strcmp(r, "_strcmp")){
					inline_strcmp();goto skip;
				}
				if(my_strcmp(r, "_memcpy")){
					inline_memcpy();goto skip;
				}
				if(my_strcmp(r, "_memset")){
					inline_memset();goto skip;
				}
				if(my_strcmp(r, "_memmove")){
					inline_memmove();goto skip;
				}
				if(my_strcmp(r, "_memcmp")){
					inline_memcmp();goto skip;
				}
				if(my_strcmp(r, "___udivdi3")){
					inline_udivdi3();goto skip;
				}
				if(my_strcmp(r, "___umoddi3")){
					inline_umoddi3();goto skip;
				}				
			}
		}
		

		/* 单参数指令 */
		for (i = 0; q = &one_param[i][0], *q != '\0'; i++) {
			if (r = opcmp(&q[1], src0)) {
				if (*r != '\n' && *r != ';') { /* 如果没有参数则跳过 */
					r = checkparam(r); /* 逗号或分号，读到\n */
					if (r == NULL)
						break;
					if (*r == ',')
						break;
					output(strlen(tbl_nasm(q+1)),tbl_nasm(q+1)); //取消8字符限制
					output(1, "\t");
					convparam(p, *q - '0');
					output(LEN_NL, NL);
					goto skip;
				}
			}
		}

		/* 单参数的移位指令 */
		for (i = 0; q = &one_shifts[i][0], *q != '\0'; i++) {
			if (r = opcmp(&q[1], src0)) {
				if (*r != '\n' && *r != ';') { /* 如果没有参数则跳过 */
					r = checkparam(r); /* 逗号或分号，读到\n */
					if (r == NULL)
						break;
					if (*r == ',')
						break;
					output(strlen(tbl_nasm(q+1)),tbl_nasm(q+1)); //取消8字符限制 
					output(1, "\t");
					convparam(p, *q - '0');
					output(2 + LEN_NL, ",1" NL);
					goto skip;
				}
			}
		}

		/* 双参数指令（交换类型） */
		for (i = 0; q = &two_params[i][0], *q != '\0'; i++) {
			if (r = opcmp(&q[1], src0)) {
				if (*r != '\n' && *r != ';') { /* 如果没有参数则跳过 */
					r = checkparam(p);
					if (r == NULL)
						break;
					if (*r != ',')
						break;
					s = checkparam(r + 1);
					if (s == NULL)
						break;
					if (*s == ',')
						break;
					output(strlen(tbl_nasm(q+1)),tbl_nasm(q+1)); //取消8字符限制
					output(1, "\t");
					convparam(r + 1, *q - '0');
					output(1, ",");
					convparam(p, *q - '0');
					output(LEN_NL, NL);
					goto skip;
				}
			}
		}

		/* 三参数指令（逆序类型） */
		for (i = 0; q = &three_params[i][0], *q != '\0'; i++) {
			if (r = opcmp(&q[1], src0)) {
				if (*r != '\n' && *r != ';') { /* 如果没有参数则跳过 */
					r = checkparam(r);
					if (r == NULL)
						break;
					if (*r != ',')
						break;
					s = checkparam(r + 1);
					if (s == NULL)
						break;
					if (*s != ',')
						break;
					t = checkparam(s + 1);
					if (t == NULL)
						break;
					if (*t == ',')
						break;
					output(strlen(tbl_nasm(q+1)),tbl_nasm(q+1)); //取消8字符限制
					output(1, "\t");
					convparam(s + 1, *q - '0');
					output(1, ",");
					convparam(r + 1, *q - '0');
					output(1, ",");
					convparam(p, *q - '0');
					output(LEN_NL, NL);
					goto skip;
				}
			}
		}

		/* 双参数指令（交换类型，FDIV/FSUB专用） */
		for (i = 0; q = &fdivfsub[i][0], *q != '\0'; i++) {
			if (r = opcmp(&q[1], src0)) {
				if (*r != '\n' && *r != ';') { /* 如果没有参数则跳过 */
					r = checkparam(r);
					if (r == NULL)
						break;
					if (*r != ',')
						break;
					s = checkparam(r + 1);
					if (s == NULL)
						break;
					if (*s == ',')
						break;
					t = skipspace(p);
					c = '0';
					output(strlen(&q[9]), &q[9]);
					if (t[0] == '%' && t[1] == 's' && t[2] == 't' && t[3] != '(')
						c = '1';
					if (c == *q)
						output(1, "R");
					output(1, "\t");
					convparam(r + 1, 3);
					output(1, ",");
					convparam(p, 3);
					output(LEN_NL, NL);
					goto skip;
				}
			}
		}

unknown:
		/* 不符合 */
		output(LEN_NL, NL);
		goto err_skip;

	} while (src0 < src1);

no_src:
	return dest0_;
err:
	return NULL;
}

static UCHAR *checkparam(UCHAR *p)
{
	p = skipspace(p);
	/*NEW*/
	/*若有段超越前缀，去除并将剩余部分按mem解析*/
	if(is_seg_prefix(p)){
		p=skipspace(p+4);
		goto mem;
	}
	
	if (*p == '%') { /* reg */
		p = skipspace(p + 1);
		if (*p == ',')
			goto err;
		if (*p == '\n')
			goto err;
		if (*p == ';')
			goto err;
		p = getparam(p);
		p = skipspace(p);
		goto fin;
	}

	if (*p == '$') { /* imm */
		p = skipspace(p + 1);
		if (*p == ',')
			goto err;
		if (*p == '\n')
			goto err;
		if (*p == ';')
			goto err;
		do {
			p++;
		} while (*p != '\n' && *p != ',' && *p != ';');
		goto fin;
	}

	if (*p == '\n')
		goto err;
	if (*p == ',')
		goto err;
	if (*p == ';')
		goto err;
		
mem:
	/* mem */
	if (*p != '(') {
		do {
			p++;
			if (*p == '\n')
				goto fin;
			if (*p == ',')
				goto fin;
			if (*p == ';')
				goto fin;
		} while (*p != '(');
	}
	p = skipspace(p + 1);
	if (*p == '%') { /* base */
		p = skipspace(p + 1);
		if (*p == ',')
			goto err;
		if (*p == ')')
			goto err;
		do {
			if (*p++ == '\n')
				goto err;
		} while (*p != ',' && *p != ')');
	}
	if (*p == ')') {
fin2:	
		p++;
		goto fin;
	}
	if (*p != ',')
		goto err;
	p = skipspace(p + 1);
	if (*p == ')')
		goto fin2;
	if (*p != '1' && *p != '%')
		goto err;
	if (*p == '%') {
		p = skipspace(p + 1);
		if (*p == ',')
			goto err;
		if (*p == ')')
			goto err;
		do {
			if (*p++ == '\n')
				goto err;
		} while (*p != ',' && *p != ')');
	}
	if (*p == '1')
		p = skipspace(p + 1);
	if (*p == ')')
		goto fin2;
	do {
		if (*p++ == '\n')
			goto err;
	} while (*p != ')');
	goto fin2;

err:
	p = NULL;
fin:
	return p;
}

static void convparam32(UCHAR *p, int i)
{
	UCHAR c, *q;
retry:
	p = skipspace(p);
	if(is_seg_prefix(p)){
		UCHAR s1 = p[1], s2 = p[2];
		p += 4;
		if (i == 1)      output(6, "BYTE [");
		else if (i == 2) output(6, "WORD [");
		else if (i == 3) output(1, "[");
		else if (i == 4) output(7, "DWORD [");
		else if (i == 8) output(7, "QWORD [");
		else if (i == 9) output(7, "TWORD [");
		if ('a' <= s1 && s1 <= 'z') s1 -= 32;
		if ('a' <= s2 && s2 <= 'z') s2 -= 32;
		output(1, &s1);
		output(1, &s2);
		output(1, ":");
		goto mem2;
	}
	if (*p == '%') { /* reg */
		p = skipspace(p + 1);
		if (p[0] == 's' && p[1] == 't' && p[2] != '(') {
			if (dest0_ + 3 >= dest1_)
				dest0_ = NULL;
			if (dest0_ == NULL)
				goto fin;
			p += 2;
			dest0_[0] = 'S';
			dest0_[1] = 'T';
			dest0_[2] = '0';
			dest0_ += 3;
		}
		for (;;) {
			c = *p++;
			if (c == ',')
				goto fin;
			if (c == ';')
				goto fin;
			if (c <= ' ')
				goto fin;
			if ('a' <= c && c <= 'z')
				c += 'A' - 'a';
			if (c == '(')
				continue;
			if (c == ')')
				continue;
			if (dest0_ >= dest1_)
				dest0_ = NULL;
			if (dest0_ == NULL)
				goto fin;
			*dest0_++ = c;
		}
	}
	if (*p == '$') { /* imm */
		p = skipspace(p + 1);
imm:
		for (;;) {
			c = *p++;
			if (c == ',')
				goto fin;
			if (c == ';')
				goto fin;
			if (c == '\n')
				goto fin;
			if (c == '\r')
				goto fin;
			if (dest0_ >= dest1_)
				dest0_ = NULL;
			if (dest0_ == NULL)
				goto fin;
			*dest0_++ = c;
		}
	}
	if (i == 0) { /* call、jmp 等 */
		i += 4;
		if (*p == '*') {
			p++;
			goto retry;
		}
		q = p;
		for (;;) {
			if (*q == ',')
				break;
			if (*q == ';')
				break;
			if (*q == '\n')
				break;
			if (*q == '(')
				goto mem;
			q++;
		}
		goto imm;
	}
mem:
	/* mem */
	if (i == 1)
		output(6, "BYTE [");
	if (i == 2)
		output(6, "WORD [");
	if (i == 3)
		output(1, "[");
	if (i == 4)
		output(7, "DWORD [");
	if (i == 8)
		output(7, "QWORD [");
	if (i == 9)
		output(7, "TWORD [");
mem2: 
	c = 0;
	if (*p != '(') {
		do {
			c = *p++;
			if (c == ',')
				goto fin2;
			if (c == ';')
				goto fin2;
			if (c == '\n')
				goto fin2;
			if (c == '\r')
				goto fin2;
			if (dest0_ >= dest1_)
				dest0_ = NULL;
			if (dest0_ == NULL)
				goto fin;
			*dest0_++ = c;
		} while (*p != '(');
	}
	p = skipspace(p + 1);
	if (*p == '%') { /* base */
		p = skipspace(p + 1);
		if (c)
			output(1, "+");
		do {
			c = *p++;
			if ('a' <= c && c <= 'z')
				c += 'A' - 'a';
			if (dest0_ >= dest1_)
				dest0_ = NULL;
			if (dest0_ == NULL)
				goto fin;
			*dest0_++ = c;
		} while (*p != ',' && *p != ')');
	}
	if (*p == ')')
		goto fin2;
	p = skipspace(p + 1);
	if (*p == ')')
		goto fin2;
	if (*p == '%') { /* index */
		p = skipspace(p + 1);
		if (c)
			output(1, "+");
		do {
			c = *p++;
			if ('a' <= c && c <= 'z')
				c += 'A' - 'a';
			if (dest0_ >= dest1_)
				dest0_ = NULL;
			if (dest0_ == NULL)
				goto fin;
			*dest0_++ = c;
		} while (*p != ',' && *p != ')');
		output(1, "*");
		c = 1;
	}
	if (*p == '1')
		p = skipspace(p + 1);
	if (*p == ')') {
fin3:
		if (c == 1)
			output(1, "1");
		goto fin2;
	}
	p = skipspace(p + 1);
	if (*p == ')')
		goto fin3;
	do {
		if (dest0_ >= dest1_)
			dest0_ = NULL;
		if (dest0_ == NULL)
			goto fin;
		*dest0_++ = *p++;
	} while (*p != ')');
fin2:
	output(1, "]");
fin:
	return;
}

static void convparam64(UCHAR *p, int i)
{
	UCHAR c, *q;
retry:
	p = skipspace(p);
	if(is_seg_prefix(p)){
		UCHAR s1 = p[1], s2 = p[2];
		p += 4;
		if (i == 1)      output(6, "BYTE [");
		else if (i == 2) output(6, "WORD [");
		else if (i == 3) output(1, "[");
		else if (i == 4) output(7, "DWORD [");
		else if (i == 8) output(7, "QWORD [");
		else if (i == 9) output(7, "TWORD [");
		if ('a' <= s1 && s1 <= 'z') s1 -= 32;
		if ('a' <= s2 && s2 <= 'z') s2 -= 32;
		output(1, &s1);
		output(1, &s2);
		output(1, ":");
		goto mem2;
	}
	if (*p == '%') { /* reg */
		p = skipspace(p + 1);
		if (p[0] == 's' && p[1] == 't' && p[2] != '(') {
			if (dest0_ + 3 >= dest1_)
				dest0_ = NULL;
			if (dest0_ == NULL)
				goto fin;
			p += 2;
			dest0_[0] = 'S';
			dest0_[1] = 'T';
			dest0_[2] = '0';
			dest0_ += 3;
		}
		for (;;) {
			c = *p++;
			if (c == ',')
				goto fin;
			if (c == ';')
				goto fin;
			if (c <= ' ')
				goto fin;
			if ('a' <= c && c <= 'z')
				c += 'A' - 'a';
			if (c == '(')
				continue;
			if (c == ')')
				continue;
			if (dest0_ >= dest1_)
				dest0_ = NULL;
			if (dest0_ == NULL)
				goto fin;
			*dest0_++ = c;
		}
	}
	if (*p == '$') { /* imm */
		p = skipspace(p + 1);
imm:
		for (;;) {
			c = *p++;
			if (c == ',')
				goto fin;
			if (c == ';')
				goto fin;
			if (c == '\n')
				goto fin;
			if (c == '\r')
				goto fin;
			if (dest0_ >= dest1_)
				dest0_ = NULL;
			if (dest0_ == NULL)
				goto fin;
			*dest0_++ = c;
		}
	}
	if (i == 0) { /* call、jmp 等 */
		i += 8;   /*还有这里不同*/
		if (*p == '*') {
			p++;
			goto retry;
		}
		q = p;
		for (;;) {
			if (*q == ',')
				break;
			if (*q == ';')
				break;
			if (*q == '\n')
				break;
			if (*q == '(')
				goto mem;
			q++;
		}
		goto imm;
	}
mem:
	/* mem */
	{
		/*如果是RIP相对寻址*/
		UCHAR offbuf[256];
		int offlen = 0;
		UCHAR *qq = p;
		if (*qq != '(') {
			do {
				c = *qq++;
				if (c == ',') goto mem3;
				if (c == ';') goto mem3;
				if (c == '\n') goto mem3;
				if (c == '\r') goto mem3;
				if (offlen < 255)
					offbuf[offlen++] = c;
			} while (*qq != '(');
		}
		qq++;
		qq = skipspace(qq);
		if (qq[0] == '%' && qq[1] == 'r' && qq[2] == 'i' && qq[3] == 'p') {
			UCHAR *r2 = qq + 4;
			r2 = skipspace(r2);
			if (*r2 == ')') {
				if (i == 1)      outputf("BYTE [");
				else if (i == 2) outputf("WORD [");
				else if (i == 3) outputf("[");
				else if (i == 4) outputf("DWORD [");
				else if (i == 8) outputf("QWORD [");
				else if (i == 9) outputf("TWORD [");
				outputf("REL %.*s]", offlen, (char*)offbuf);
				p = r2 + 1;
				goto fin;
			}
		}
	}
mem3:
	if (i == 1)
		output(6, "BYTE [");
	if (i == 2)
		output(6, "WORD [");
	if (i == 3)
		output(1, "[");
	if (i == 4)
		output(7, "DWORD [");
	if (i == 8)
		output(7, "QWORD [");
	if (i == 9)
		output(7, "TWORD [");
mem2: 
	c = 0;
	if (*p != '(') {
		do {
			c = *p++;
			if (c == ',')
				goto fin2;
			if (c == ';')
				goto fin2;
			if (c == '\n')
				goto fin2;
			if (c == '\r')
				goto fin2;
			if (dest0_ >= dest1_)
				dest0_ = NULL;
			if (dest0_ == NULL)
				goto fin;
			*dest0_++ = c;
		} while (*p != '(');
	}
	p = skipspace(p + 1);
	if (*p == '%') { /* base */
		p = skipspace(p + 1);
		if (c)
			output(1, "+");
		do {
			c = *p++;
			if ('a' <= c && c <= 'z')
				c += 'A' - 'a';
			if (dest0_ >= dest1_)
				dest0_ = NULL;
			if (dest0_ == NULL)
				goto fin;
			*dest0_++ = c;
		} while (*p != ',' && *p != ')');
	}
	if (*p == ')')
		goto fin2;
	p = skipspace(p + 1);
	if (*p == ')')
		goto fin2;
	if (*p == '%') { /* index */
		p = skipspace(p + 1);
		if (c)
			output(1, "+");
		do {
			c = *p++;
			if ('a' <= c && c <= 'z')
				c += 'A' - 'a';
			if (dest0_ >= dest1_)
				dest0_ = NULL;
			if (dest0_ == NULL)
				goto fin;
			*dest0_++ = c;
		} while (*p != ',' && *p != ')');
		output(1, "*");
		c = 1;
	}
	if (*p == '1')
		p = skipspace(p + 1);
	if (*p == ')') {
fin3:
		if (c == 1)
			output(1, "1");
		goto fin2;
	}
	p = skipspace(p + 1);
	if (*p == ')')
		goto fin3;
	do {
		if (dest0_ >= dest1_)
			dest0_ = NULL;
		if (dest0_ == NULL)
			goto fin;
		*dest0_++ = *p++;
	} while (*p != ')');
fin2:
	output(1, "]");
fin:
	return;
}


