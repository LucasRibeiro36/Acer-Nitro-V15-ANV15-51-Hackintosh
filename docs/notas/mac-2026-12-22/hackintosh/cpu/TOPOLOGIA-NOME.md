# Topologia e nome da CPU (2026-12-21)

Nada foi alterado. Leitura de sysctl, ioreg e NVRAM, mais os fontes: CpuTopologyRebuild 2.0.2
(`~/hackintosh/cpu/src-ctr`, tag 2.0.2) e RestrictEvents 1.1.6 (`~/hackintosh/cpu/src-restrictevents`).

CPU real [log do OpenCore]: i5-13420H, `B06A2`, modelo 0xBA. São 4 P-cores com HT e 4 E-cores = 8 núcleos e
12 threads. O macOS vê um Comet Lake (modelo 165, `hw.cpufamily` 0x1CF8A03E) por causa do `Cpuid1Data`.

## 1. Topologia

### O que o CpuTopologyRebuild deve dar [lido no README e no código]
- Sem `ctrsmt` (o seu caso, sem boot-arg nem NVRAM), o modo padrão é "SMT spoof": cada E-core vira mais uma thread
  de um P-core.
- No código (`CpuTopologyRebuild.cpp`, função de rebuild): primeiro junta a thread HT ao seu P-core (2 por núcleo);
  depois divide os E-cores entre os P-cores (`e0_count / p0_count` = 4/4 = 1 por P-core). Resultado: **4 núcleos com
  3 threads cada = 4c12t**. Por fim, `physical_cpu_max = p0 + e0 = 8`, porque `hide_e_core` só vale com `ctrsmt=full`.
- A tabela do README dá o mesmo padrão: 6P+4E+HT → 6c16t, 8P+8E+HT → 8c24t. Para 4P+4E+HT, o esperado é **4c12t**.
- O README só fala de Alder e Raptor Lake de forma geral, sem uma lista de modelos. O código separa P e E pelos APIC
  IDs, não pela geração do Lilu, então o modelo 0xBA não atrapalha.

### O que o macOS mostra [medido]
| Chave | Valor | Leitura |
| --- | --- | --- |
| `hw.physicalcpu` / `hw.logicalcpu` | 4 / 12 | **certo** para o modo padrão |
| `hw.perflevel0.physicalcpu_max` / `logicalcpu_max` | 8 / 12 | a contagem real (P+E) |
| `hw.nperflevels` | 1 ("Standard") | o macOS Intel não separa P e E em níveis de desempenho |
| `machdep.cpu.core_count` / `thread_count` | 12 / 12 | sem `-ctrfixcnt` o core_count não é corrigido (esperado) |
| `machdep.cpu.cores_per_package` / `logical_per_package` | 128 / 128 | valor bruto do CPUID emulado, cosmético |
| `system_profiler` "Total Number of Cores" | 8 | "System Information show actual core count (P+E)", como diz o README |
| `hw.cacheconfig` | `12 1 1 12` | o L1 e o L2 aparecem como de 1 CPU cada (vem do CPUID, não do agrupamento) |

- **ioreg:** o kext só publica `VersionInfo = "REL-202-2025-02-11"` (sob o primeiro `processor`). Ele não expõe o
  agrupamento no ioreg nem por sysctl.
- **Agrupamento**, deduzido do código (não há como medir sem a versão DEBUG):
  núcleo 0 = P0 + P0-HT + E0; núcleo 1 = P1 + P1-HT + E1; núcleo 2 = P2 + P2-HT + E2; núcleo 3 = P3 + P3-HT + E3.
- A linha `SYSLOG "%d P-Cores + %d E-Cores"` não aparece no log unificado deste boot. Os números batem mesmo assim.
- **Conclusão:** 4/12 é o resultado previsto e está certo. Para ver 8 núcleos no `hw.physicalcpu`, existe
  `ctrsmt=off` (8c12t, que o README diz ser mais lento). `-ctrfixcnt` exige o AppleMCEReporterDisabler. Nenhum dos
  dois é necessário.

## 2. Nome "Unknown"

### Por que não mudou [medido + lido no código]
- **O `cpuname` não está ativo.** Os boot-args deste boot têm `revpatch=sbvmm`, sem `cpuname`. O config.plist do
  pendrive também. O RestrictEvents lê primeiro o boot-arg `revpatch` e só olha a NVRAM se ele não existir; e não há
  `revpatch` na NVRAM. Com `revpatch=sbvmm`, `enableCpuNamePatching` fica falso.
- As variáveis da NVRAM **já estão lá, mas são ignoradas**: `revcpu = 1` e `revcpuname = "Intel Core i5-13420H"`.
  O `needsCpuNamePatch()` só é chamado quando `enableCpuNamePatching` é verdadeiro.
- O `cpuname` foi tirado de propósito no XE-13 (2026-11-13), depois do crash do XE-12 (`wex-1.md` e
  `wxe-study-2026-11-22.md`, `tools/hybrid/wex-config.py`: troca `revpatch=sbvmm,cpuname` → `revpatch=sbvmm`).
- O "Unknown" vem do AppleSystemInfo: ele não tem nome para um "Comet Lake" de 12 núcleos num MacBookPro16,1.

### Como o patch funciona e de onde pode vir o crash [lido no código; a causa do XE-12 não está provada]
- O RestrictEvents procura no AppleSystemInfo (no dyld shared cache) uma string escolhida por
  `cpuid_info()->core_count`. Aqui ela vale 12, então procura `"\0" "12-Core Intel Xeon W"` (22 bytes).
- Depois escreve por cima `"\0" + revcpuname + "\0"`, com `len + 2` bytes, **sem conferir se cabe**.
- Se o nome for maior que a string procurada, ele sobrescreve os bytes seguintes da página da biblioteca. Isso pode
  derrubar quem usa o AppleSystemInfo (Ajustes do Sistema e `system_profiler`). Sem `revcpuname`, ele usaria o nome do
  CPUID, "13th Gen Intel(R) Core(TM) i5-13420H" (36 caracteres, 38 bytes), e ultrapassaria 16 bytes.
- O README pede "max 48 characters, 20 or less recommended" pelo mesmo motivo.
- `"Intel Core i5-13420H"` tem **20 caracteres = 22 bytes**, exatamente o tamanho de `"12-Core Intel Xeon W"`.
  A string procurada existe uma vez no shared cache do 15.8.4 [medido].
- Não sei qual era o `core_count` nem o `revcpuname` no XE-12. O template da EFI tinha `"Intel Core i9-13900H"` (também
  20). Há ainda o RTX-8, em que o AppleSystemInfo caiu por cerca de 1 min sem `cpuname` (causa desconhecida). Então
  **não está provado** que o tamanho do nome foi a causa.

### Opções, da mais segura para a menos
| Opção | Mexe no AppleSystemInfo? | Resultado esperado | Risco do crash |
| --- | --- | --- | --- |
| Deixar como está (`revpatch=sbvmm`) | não | "Unknown" | nenhum (estado atual, estável desde o XE-13) |
| `ProcessorType` em PlatformInfo/Generic | não (só SMBIOS) | provavelmente continua "Unknown": o OpenCore já detecta `0x0605` sozinho [log do OC] | nenhum desse tipo |
| `revpatch=sbvmm,cpuname` com o `revcpuname` atual (20 caracteres) e o `revcpu=1` que já estão na NVRAM | sim, por cima de 22 bytes de mesmo tamanho | "Intel Core i5-13420H" | baixo, mas **não provado**: é o mesmo recurso que caiu no XE-12 |
| `revpatch=…,cpuname` sem `revcpuname`, ou com um nome maior que 20 | sim, e ultrapassa | nome longo | **alto**: sobrescreve 16 bytes além da string |

- **Qual evita o crash:** com certeza, deixar o `cpuname` desligado ou usar `ProcessorType`, porque nenhum dos dois
  toca na memória do AppleSystemInfo. Se quiser o nome, a única forma razoável é `cpuname` com `revcpuname` de **até
  20 caracteres** (o atual serve) e `core_count` em 12.
- Se o `core_count` mudar (`-ctrfixcnt`, `ctrsmt` ou outra versão do kext), a string procurada muda (por exemplo
  `"8-Core Intel Xeon W"`, 19 caracteres), e um nome de 20 caracteres passaria 1 byte.
- **Se for testar:** o risco é só para programas, não para o boot. Se Ajustes ou `system_profiler` caírem, tirar
  `cpuname` dos boot-args resolve, como no XE-13. A mudança é na EFI (boot-args), pelo caminho de sempre.
