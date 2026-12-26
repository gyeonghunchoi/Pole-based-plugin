# 코드 서명 하는 법

코드 서명은 "이 파일은 이 사람이 만들었고 그 뒤로 바뀌지 않았다"는 도장이에요. 도장에는 **신원 확인을 거쳐 발급받은 인증서**가 필요해서 만든 사람이 직접 신청해야 해요. 신청이 끝나면 나머지는 GitHub Actions가 자동으로 해요.

## 어떤 방법이 있나 (2026년 12월 기준)

| 방법 | 비용 | 이 프로젝트에 맞나 |
|---|---|---|
| [SignPath Foundation](https://signpath.org/) | 무료 | **추천.** 오픈소스 전용. 서명에 표시되는 이름은 SignPath Foundation |
| [Certum Open Source](https://shop.certum.eu/open-source-code-signing-on-simplysign.html) | 49유로 | SignPath에서 거절되면. 서명에 본인 이름이 나오고 신분증 확인이 필요 |
| [Azure Artifact Signing](https://learn.microsoft.com/en-us/windows/apps/package-and-deploy/code-signing-options) | 월 약 10달러 | 안 됨. 개인은 미국·캐나다만 가능 |
| 직접 만든 인증서 | 무료 | 안 됨. 다른 PC에서는 경고가 더 심해짐 |

**서명해도 경고가 바로 사라지지는 않아요.** Windows의 SmartScreen은 내려받은 사람 수로도 평판을 쌓아요. 비싼 EV 인증서도 2024년부터는 같아요.

## SignPath로 하는 순서

1. **2단계 인증 켜기**: GitHub 오른쪽 위 프로필 > Settings > Password and authentication. SignPath의 필수 조건이에요.
2. **공개 릴리스 만들기**: 이미 배포된 프로그램만 신청할 수 있어요. 저장소 첫 화면 오른쪽의 Releases > Draft a new release > 태그에 `v0.2.0` 입력 > Publish release. 약 15분 뒤 Windows 파일이 릴리스에 자동으로 붙어요.
3. **신청하기**: [signpath.org](https://signpath.org/)에서 신청해요. 저장소 주소는 `https://github.com/gyeonghunchoi/Pole-based-plugin`, 라이선스는 `AGPL-3.0`이에요. 승인은 SignPath가 정하고, 새 프로젝트라 거절될 수도 있어요.
4. **서명 정책 싣기**: 승인되면 아래 "정책 문구"를 README에 넣어야 해요.
5. **GitHub에 값 넣기**: 저장소 Settings > Secrets and variables > Actions.
   - Secrets 탭: `SIGNPATH_API_TOKEN` (SignPath에서 만든 토큰. 채팅이나 코드에 적지 마세요)
   - Variables 탭: `SIGNPATH_ORGANIZATION_ID`, `SIGNPATH_PROJECT_SLUG`, `SIGNPATH_POLICY_SLUG`
6. **SignPath 쪽 설정**: GitHub.com을 Trusted Build System으로 연결하고, SignPath GitHub App을 이 저장소에 설치해요. 서명할 파일은 zip 안의 `CEFilter.exe`와 `CEFilter.vst3/Contents/x86_64-win/CEFilter.vst3`예요.

이 값이 들어가면 main 빌드와 릴리스가 자동으로 서명돼요. 값이 없으면 지금처럼 서명 없이 만들어져요.

## 정책 문구 (승인된 뒤 README에 넣기)

```
## Code signing policy
Free code signing provided by [SignPath.io](https://signpath.io), certificate by [SignPath Foundation](https://signpath.org).
- Author, reviewer and approver: [gyeonghunchoi](https://github.com/gyeonghunchoi)
- Privacy: this program does not transfer any information to other networked systems unless the user asks for it.
  AI prompts go to Ollama on the same PC, or, only if the user stores an API key, to the company that key belongs to.
```
