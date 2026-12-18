use crate::reference::reduction_reference;
use crate::response::{parse_response, SimulatorResponse, WorkloadKind, WorkloadResult};
use crate::simulator::{run_simulator, SimulatorError};
use serde_json::json;
use std::fmt;
use std::path::Path;

const CASES: [(usize, usize); 4] = [(7, 32), (32, 32), (65, 32), (129, 64)];
#[cfg(test)]
const SHARED_INPUT_LENGTHS: [usize; 2] = [37, 1_003];
#[cfg(test)]
const SHARED_BLOCK_SIZE: usize = 128;

fn deterministic_inputs(length: usize) -> Vec<u32> {
    (0..length)
        .map(|index| match index % 3 {
            0 => u32::MAX,
            1 => 1,
            _ => index as u32,
        })
        .collect()
}

#[derive(Debug)]
pub struct ReductionValidationError(String);

impl fmt::Display for ReductionValidationError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.write_str(&self.0)
    }
}

impl std::error::Error for ReductionValidationError {}

fn validate_case(
    executable: &Path,
    values: &[u32],
    block_size: usize,
) -> Result<(), ReductionValidationError> {
    let grid_x = values.len().div_ceil(block_size);
    let context = format!(
        "reduction (length {}, grid {grid_x}x1x1, block {block_size}x1x1)",
        values.len()
    );
    let expected = reduction_reference(values, block_size).map_err(|error| {
        ReductionValidationError(format!("{context}: reference failed: {error}"))
    })?;
    let request = json!({
        "workload": "reduction",
        "launch": {
            "grid": {"x": grid_x, "y": 1, "z": 1},
            "block": {"x": block_size, "y": 1, "z": 1}
        },
        "dimensions": {"length": values.len()},
        "inputs": {"values": values}
    });
    let output = run_simulator(executable, &request.to_string())
        .map_err(|error: SimulatorError| ReductionValidationError(format!("{context}: {error}")))?;
    let response = parse_response(&output).map_err(|error| {
        let stderr = output.stderr.trim();
        let diagnostic = if stderr.is_empty() {
            String::new()
        } else {
            format!("; stderr: {stderr}")
        };
        ReductionValidationError(format!(
            "{context}: invalid simulator response: {error}{diagnostic}"
        ))
    })?;
    let success = match response {
        SimulatorResponse::Success(success) => success,
        SimulatorResponse::Error(error) => {
            return Err(ReductionValidationError(format!(
                "{context}: simulator returned {:?}: {}",
                error.code, error.message
            )))
        }
    };
    if success.workload != WorkloadKind::Reduction {
        return Err(ReductionValidationError(format!(
            "{context}: response workload mismatch (expected Reduction, got {:?})",
            success.workload
        )));
    }
    let actual = match success.result {
        WorkloadResult::BlockSums(sums) => sums,
        WorkloadResult::Values(_) => {
            return Err(ReductionValidationError(format!(
                "{context}: expected result.blockSums, got result.values"
            )))
        }
    };
    if actual.len() != expected.len() {
        return Err(ReductionValidationError(format!(
            "{context}: block sum count mismatch (expected {}, got {})",
            expected.len(),
            actual.len()
        )));
    }
    for (index, (&expected_sum, &actual_sum)) in expected.iter().zip(&actual).enumerate() {
        if expected_sum != actual_sum {
            return Err(ReductionValidationError(format!(
                "{context}: mismatch at block {index}: expected {expected_sum}, got {actual_sum}"
            )));
        }
    }
    let expected_total = expected
        .iter()
        .fold(0u32, |sum, &value| sum.wrapping_add(value));
    let actual_total = actual
        .iter()
        .fold(0u32, |sum, &value| sum.wrapping_add(value));
    if expected_total != actual_total {
        return Err(ReductionValidationError(format!(
            "{context}: wrapping aggregate mismatch: expected {expected_total}, got {actual_total}"
        )));
    }
    Ok(())
}

pub fn validate_reductions(executable: &Path) -> Result<usize, ReductionValidationError> {
    for (length, block_size) in CASES {
        let values = deterministic_inputs(length);
        validate_case(executable, &values, block_size)?;
    }
    Ok(CASES.len())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn reduction_inputs_are_repeatable_and_case_count_is_stable() {
        assert_eq!(deterministic_inputs(65), deterministic_inputs(65));
        assert_eq!(CASES.len(), 4);
    }

    #[test]
    fn production_reductions_match_references() {
        let executable = crate::simulator::simulator_executable_path();
        let count = validate_reductions(&executable).unwrap_or_else(|error| {
            panic!(
                "end-to-end validation using {} failed: {error}",
                executable.display()
            )
        });
        assert_eq!(count, CASES.len());
    }

    #[test]
    fn phase_641_shared_reduction_inputs_match_production() {
        let executable = crate::simulator::simulator_executable_path();
        for length in SHARED_INPUT_LENGTHS {
            let values: Vec<u32> = (0..length)
                .map(|i| (i as u32).wrapping_mul(19).wrapping_add(5))
                .collect();
            validate_case(&executable, &values, SHARED_BLOCK_SIZE)
                .unwrap_or_else(|error| panic!("shared-input validation failed: {error}"));
        }
    }
}
