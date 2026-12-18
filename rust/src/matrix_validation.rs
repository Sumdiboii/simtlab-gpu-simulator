use crate::reference::matrix_mul_reference;
use crate::response::{parse_response, SimulatorResponse, WorkloadKind, WorkloadResult};
use crate::simulator::{run_simulator, SimulatorError};
use serde_json::json;
use std::fmt;
use std::path::Path;

const TILE_SIZE: u64 = 8;
const CASES: [(u64, u64, u64); 4] = [(2, 2, 2), (3, 2, 4), (9, 7, 13), (17, 19, 10)];

fn deterministic_inputs(rows: u64, columns: u64, inner: u64) -> (Vec<u32>, Vec<u32>) {
    let a = (0..rows * inner)
        .map(|index| {
            if index % 3 == 0 {
                u32::MAX
            } else {
                index as u32 + 2
            }
        })
        .collect();
    let b = (0..inner * columns)
        .map(|index| {
            if index % 4 == 0 {
                u32::MAX - 1
            } else {
                index as u32 + 5
            }
        })
        .collect();
    (a, b)
}

#[derive(Debug)]
pub struct MatrixValidationError(String);

impl fmt::Display for MatrixValidationError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.write_str(&self.0)
    }
}

impl std::error::Error for MatrixValidationError {}

fn validate_case(
    executable: &Path,
    rows: u64,
    columns: u64,
    inner: u64,
    a: &[u32],
    b: &[u32],
) -> Result<(), MatrixValidationError> {
    let grid_x = columns.div_ceil(TILE_SIZE);
    let grid_y = rows.div_ceil(TILE_SIZE);
    let context = format!(
        "matrix_mul ({rows}x{inner} by {inner}x{columns}, grid {grid_x}x{grid_y}x1, block 8x8x1)"
    );
    let expected = matrix_mul_reference(a, b, rows, columns, inner)
        .map_err(|error| MatrixValidationError(format!("{context}: reference failed: {error}")))?;
    let request = json!({
        "workload": "matrix_mul",
        "launch": {
            "grid": {"x": grid_x, "y": grid_y, "z": 1},
            "block": {"x": TILE_SIZE, "y": TILE_SIZE, "z": 1}
        },
        "dimensions": {"rows": rows, "columns": columns, "inner": inner},
        "inputs": {"a": a, "b": b}
    });
    let output = run_simulator(executable, &request.to_string())
        .map_err(|error: SimulatorError| MatrixValidationError(format!("{context}: {error}")))?;
    let response = parse_response(&output).map_err(|error| {
        let stderr = output.stderr.trim();
        let diagnostic = if stderr.is_empty() {
            String::new()
        } else {
            format!("; stderr: {stderr}")
        };
        MatrixValidationError(format!(
            "{context}: invalid simulator response: {error}{diagnostic}"
        ))
    })?;
    let success = match response {
        SimulatorResponse::Success(success) => success,
        SimulatorResponse::Error(error) => {
            return Err(MatrixValidationError(format!(
                "{context}: simulator returned {:?}: {}",
                error.code, error.message
            )))
        }
    };
    if success.workload != WorkloadKind::MatrixMul {
        return Err(MatrixValidationError(format!(
            "{context}: response workload mismatch (expected MatrixMul, got {:?})",
            success.workload
        )));
    }
    let actual = match success.result {
        WorkloadResult::Values(values) => values,
        WorkloadResult::BlockSums(_) => {
            return Err(MatrixValidationError(format!(
                "{context}: expected result.values, got result.blockSums"
            )))
        }
    };
    if actual.len() != expected.len() {
        return Err(MatrixValidationError(format!(
            "{context}: output length mismatch (expected {}, got {})",
            expected.len(),
            actual.len()
        )));
    }
    for (index, (&expected_value, &actual_value)) in expected.iter().zip(&actual).enumerate() {
        if expected_value != actual_value {
            return Err(MatrixValidationError(format!(
                "{context}: mismatch at output index {index}: expected {expected_value}, got {actual_value}"
            )));
        }
    }
    Ok(())
}

pub fn validate_matrices(executable: &Path) -> Result<usize, MatrixValidationError> {
    for (rows, columns, inner) in CASES {
        let (a, b) = deterministic_inputs(rows, columns, inner);
        validate_case(executable, rows, columns, inner, &a, &b)?;
    }
    Ok(CASES.len())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn matrix_inputs_are_repeatable_and_case_count_is_stable() {
        assert_eq!(
            deterministic_inputs(9, 7, 13),
            deterministic_inputs(9, 7, 13)
        );
        assert_eq!(CASES.len(), 4);
    }

    #[test]
    fn production_matrices_match_references() {
        let executable = crate::simulator::simulator_executable_path();
        let count = validate_matrices(&executable).unwrap_or_else(|error| {
            panic!(
                "end-to-end validation using {} failed: {error}",
                executable.display()
            )
        });
        assert_eq!(count, CASES.len());
    }
}
