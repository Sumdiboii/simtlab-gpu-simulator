use std::fmt;
use std::io::{self, Write};
use std::path::{Path, PathBuf};
use std::process::{Child, Command, Stdio};
use std::string::FromUtf8Error;

/// Resolves the simulator executable using the harness override or repository build layout.
pub fn simulator_executable_path() -> PathBuf {
    std::env::var_os("SIMTLAB_EXECUTABLE")
        .map(PathBuf::from)
        .unwrap_or_else(|| Path::new(env!("CARGO_MANIFEST_DIR")).join("../build/simtlab"))
}

/// Captured output and termination status from invoking the simulator process.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct SimulatorOutput {
    pub exit_code: Option<i32>,
    pub stdout: String,
    pub stderr: String,
}

impl SimulatorOutput {
    /// Returns `true` when the process exited normally with an integer status code,
    /// as opposed to terminating via signal without an exit code.
    pub fn exited_normally(&self) -> bool {
        self.exit_code.is_some()
    }

    /// Returns `true` only when the process exited normally with status code `0`.
    pub fn is_success(&self) -> bool {
        self.exit_code == Some(0)
    }
}

/// Errors produced while launching, feeding stdin to, waiting on, or decoding
/// output from the simulator subprocess.
#[derive(Debug)]
pub enum SimulatorError {
    Spawn {
        executable: PathBuf,
        source: io::Error,
    },
    StdinUnavailable {
        executable: PathBuf,
    },
    StdinWrite {
        executable: PathBuf,
        source: io::Error,
    },
    Wait {
        executable: PathBuf,
        source: io::Error,
    },
    InvalidUtf8 {
        stream: &'static str,
        source: FromUtf8Error,
    },
}

impl fmt::Display for SimulatorError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            Self::Spawn { executable, source } => {
                write!(
                    f,
                    "failed to launch simulator executable '{}': {source}",
                    executable.display()
                )
            }
            Self::StdinUnavailable { executable } => {
                write!(
                    f,
                    "piped stdin handle was unavailable for '{}'",
                    executable.display()
                )
            }
            Self::StdinWrite { executable, source } => {
                write!(
                    f,
                    "failed to write request to stdin of '{}': {source}",
                    executable.display()
                )
            }
            Self::Wait { executable, source } => {
                write!(
                    f,
                    "failed while waiting for '{}': {source}",
                    executable.display()
                )
            }
            Self::InvalidUtf8 { stream, source } => {
                write!(f, "simulator {stream} was not valid UTF-8: {source}")
            }
        }
    }
}

impl std::error::Error for SimulatorError {
    fn source(&self) -> Option<&(dyn std::error::Error + 'static)> {
        match self {
            Self::Spawn { source, .. }
            | Self::StdinWrite { source, .. }
            | Self::Wait { source, .. } => Some(source),
            Self::InvalidUtf8 { source, .. } => Some(source),
            Self::StdinUnavailable { .. } => None,
        }
    }
}

fn write_request_and_close(
    child: &mut Child,
    executable_path: &Path,
    request_json: &str,
) -> Result<(), SimulatorError> {
    let mut stdin = child
        .stdin
        .take()
        .ok_or_else(|| SimulatorError::StdinUnavailable {
            executable: executable_path.to_path_buf(),
        })?;
    stdin
        .write_all(request_json.as_bytes())
        .map_err(|source| SimulatorError::StdinWrite {
            executable: executable_path.to_path_buf(),
            source,
        })?;
    stdin.flush().map_err(|source| SimulatorError::StdinWrite {
        executable: executable_path.to_path_buf(),
        source,
    })?;
    Ok(())
}

/// Invokes `executable` with `request_json` written to piped stdin, closes stdin
/// to signal EOF, and captures stdout, stderr, and exit status.
///
/// This assumes the SimtLab CLI contract: the child reads all of `stdin` until
/// EOF before writing its response to `stdout` or diagnostics to `stderr`. Writing
/// the full request and closing `stdin` prior to `wait_with_output()` therefore
/// cannot deadlock against SimtLab (unlike an arbitrary child that fills the
/// `stdout`/`stderr` pipe buffer before draining `stdin`).
///
/// If writing `stdin` fails after spawning, the child is terminated and reaped
/// before returning the error so no running or zombie child process is left behind.
pub fn run_simulator(
    executable: impl AsRef<Path>,
    request_json: &str,
) -> Result<SimulatorOutput, SimulatorError> {
    let executable_path = executable.as_ref();
    let mut child = Command::new(executable_path)
        .stdin(Stdio::piped())
        .stdout(Stdio::piped())
        .stderr(Stdio::piped())
        .spawn()
        .map_err(|source| SimulatorError::Spawn {
            executable: executable_path.to_path_buf(),
            source,
        })?;

    if let Err(err) = write_request_and_close(&mut child, executable_path, request_json) {
        let _ = child.kill();
        let _ = child.wait();
        return Err(err);
    }

    let output = child
        .wait_with_output()
        .map_err(|source| SimulatorError::Wait {
            executable: executable_path.to_path_buf(),
            source,
        })?;

    let stdout =
        String::from_utf8(output.stdout).map_err(|source| SimulatorError::InvalidUtf8 {
            stream: "stdout",
            source,
        })?;
    let stderr =
        String::from_utf8(output.stderr).map_err(|source| SimulatorError::InvalidUtf8 {
            stream: "stderr",
            source,
        })?;

    Ok(SimulatorOutput {
        exit_code: output.status.code(),
        stdout,
        stderr,
    })
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::fs;
    use std::os::unix::fs::PermissionsExt;
    use std::sync::atomic::{AtomicU64, Ordering};

    static COUNTER: AtomicU64 = AtomicU64::new(0);

    struct TempExecutable {
        path: PathBuf,
    }

    impl TempExecutable {
        fn new_script(body: &str) -> Self {
            let id = COUNTER.fetch_add(1, Ordering::Relaxed);
            let path = std::env::temp_dir().join(format!(
                "simtlab_validator_test_{}_{}.sh",
                std::process::id(),
                id
            ));
            let content = format!("#!/bin/sh\n{body}\n");
            fs::write(&path, content).expect("write test script");
            fs::set_permissions(&path, fs::Permissions::from_mode(0o755))
                .expect("chmod test script");
            Self { path }
        }

        fn path(&self) -> &Path {
            &self.path
        }
    }

    impl Drop for TempExecutable {
        fn drop(&mut self) {
            let _ = fs::remove_file(&self.path);
        }
    }

    #[test]
    fn delivers_stdin_closes_eof_and_captures_stdout_and_stderr() {
        let script =
            TempExecutable::new_script("printf 'out:'\ncat\nprintf 'err:separate\\n' >&2\nexit 0");
        let request = "{\"workload\":\"vector_add\"}\n";
        let output = run_simulator(script.path(), request).expect("subprocess should succeed");

        assert!(output.exited_normally());
        assert!(output.is_success());
        assert_eq!(output.exit_code, Some(0));
        assert_eq!(output.stdout, format!("out:{request}"));
        assert_eq!(output.stderr, "err:separate\n");
    }

    #[test]
    fn preserves_nonzero_exit_code_as_output() {
        let script = TempExecutable::new_script(
            "cat >/dev/null\nprintf '{\"ok\":false}\\n'\nprintf 'diagnostic\\n' >&2\nexit 2",
        );
        let output = run_simulator(script.path(), "{}").expect("non-zero exit is valid output");

        assert!(output.exited_normally());
        assert!(!output.is_success());
        assert_eq!(output.exit_code, Some(2));
        assert_eq!(output.stdout, "{\"ok\":false}\n");
        assert_eq!(output.stderr, "diagnostic\n");
    }

    #[test]
    fn distinguishes_signal_termination_without_exit_code() {
        let script = TempExecutable::new_script("cat >/dev/null\nkill -TERM $$");
        let output =
            run_simulator(script.path(), "{}").expect("signal termination should still wait");

        assert!(!output.exited_normally());
        assert!(!output.is_success());
        assert_eq!(output.exit_code, None);
    }

    #[test]
    fn reports_missing_executable_as_spawn_error() {
        let missing = std::env::temp_dir().join(format!(
            "simtlab_missing_executable_{}_{}",
            std::process::id(),
            COUNTER.fetch_add(1, Ordering::Relaxed)
        ));
        let err = run_simulator(&missing, "{}").expect_err("missing executable must fail");

        assert!(matches!(err, SimulatorError::Spawn { .. }));
        assert!(err.to_string().contains(&missing.display().to_string()));
    }

    #[test]
    fn reports_stdin_write_failure_when_child_closes_stdin_early() {
        let script = TempExecutable::new_script("exit 0");
        let oversized_payload = "a".repeat(512 * 1024);
        let err = run_simulator(script.path(), &oversized_payload)
            .expect_err("writing past closed stdin pipe must fail");

        assert!(matches!(err, SimulatorError::StdinWrite { .. }));
        assert!(err.to_string().contains("stdin"));
    }

    #[test]
    fn kills_and_reaps_running_child_on_stdin_write_failure() {
        let id = COUNTER.fetch_add(1, Ordering::Relaxed);
        let pid_path = std::env::temp_dir().join(format!(
            "simtlab_validator_pid_{}_{}.txt",
            std::process::id(),
            id
        ));
        struct PidFileGuard(PathBuf);
        impl Drop for PidFileGuard {
            fn drop(&mut self) {
                let _ = fs::remove_file(&self.0);
            }
        }
        let _pid_guard = PidFileGuard(pid_path.clone());

        let script = TempExecutable::new_script(&format!(
            "printf '%s\\n' \"$$\" > '{}'\nexec <&-\nexec sleep 30",
            pid_path.display()
        ));
        let oversized_payload = "a".repeat(512 * 1024);
        let err = run_simulator(script.path(), &oversized_payload)
            .expect_err("writing past closed stdin pipe must fail");

        assert!(matches!(err, SimulatorError::StdinWrite { .. }));
        let pid: u32 = fs::read_to_string(&pid_path)
            .expect("child should record its PID before closing stdin")
            .trim()
            .parse()
            .expect("recorded PID should be numeric");
        assert!(
            !Path::new(&format!("/proc/{pid}")).exists(),
            "child process {pid} should be killed and reaped on stdin-write failure"
        );
    }
}
